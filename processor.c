#define _POSIX_C_SOURCE 200809L
#include "processor.h"
#include "app_config.h"
#include "config.h"
#include "exif.h"
#include "thumbnail.h"
#include "utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/**
 * Initialize the processor state.
 * @param db The sqlite3 database pointer.
 * @return A pointer to the initialized ProcessorState, or NULL on failure.
 */
ProcessorState *processor_init(sqlite3 *db) {
  ProcessorState *state = malloc(sizeof(ProcessorState));
  memset(state, 0, sizeof(ProcessorState));

  state->status = STATUS_IDLE;
  state->total_files = 0;
  state->processed_files = 0;
  state->failed_files = 0;
  state->progress = 0.0f;

  state->db = db;
  state->file_list = NULL;
  state->stop_requested = false;

  SDL_SetAtomicInt(&state->should_update_ui, 0);

  pthread_mutex_init(&state->mutex, NULL);
  pthread_cond_init(&state->cond, NULL);

  return state;
}

/**
 * Free the processor state.
 * @param state The ProcessorState pointer to free.
 */
void processor_free(ProcessorState *state) {
  if (state) {
    if (state->file_list) {
      file_list_free(state->file_list);
    }
    pthread_mutex_destroy(&state->mutex);
    pthread_cond_destroy(&state->cond);
    free(state);
  }
}

/**
 * Worker thread function for processing media files.
 * @param arg Pointer to WorkerThreadData.
 * @return NULL.
 */
static void *worker_thread_func(void *arg) {
  WorkerThreadData *data = (WorkerThreadData *)arg;
  ProcessorState *st = data->state;

  while (true) {
    pthread_mutex_lock(&st->mutex);

    if (st->stop_requested || st->processed_files >= st->total_files) {
      pthread_mutex_unlock(&st->mutex);
      break;
    }

    int file_index = st->processed_files++;

    pthread_mutex_unlock(&st->mutex);

    if (file_index < st->file_list->count) {
      char *filepath = strdup(st->file_list->files[file_index]);

      bool success = false;
      const char *filename = strrchr(filepath, '/');
      if (filename)
        filename++;
      else
        filename = filepath;

      EXIFData exif;
      if (extract_exif_data(filepath, &exif)) {
        char *thumb_path = get_thumbnail_path_for_file(filepath);
        if (thumb_path) {
          if (!thumbnail_exists(thumb_path)) {
            generate_thumbnail(filepath, thumb_path, THUMBNAIL_SIZE);
          }

          char file_type[16];
          if (is_supported_video(filename)) {
            strcpy(file_type, "video");
          } else {
            strcpy(file_type, "image");
          }

          success =
              db_insert_media(st->db, filepath, filename, exif.capture_time,
                              file_type, thumb_path, exif.width, exif.height);
          free(thumb_path);
        }
      }

      pthread_mutex_lock(&st->mutex);
      if (!success) {
        st->failed_files++;
      }

      st->progress = (float)st->processed_files / st->total_files * 100.0f;
      snprintf(st->status_text, sizeof(st->status_text),
               "Processing %d/%d files...", st->processed_files,
               st->total_files);

      SDL_SetAtomicInt(&st->should_update_ui, 1);
      pthread_mutex_unlock(&st->mutex);

      free(filepath);
    }
  }

  free(data);
  return NULL;
}

/**
 * Scanner thread function for scanning directories and processing files.
 * @param arg Pointer to ProcessorState.
 * @return NULL.
 */
static void *scanner_thread_func(void *arg) {
  ProcessorState *state = (ProcessorState *)arg;

  pthread_mutex_lock(&state->mutex);
  state->status = STATUS_SCANNING;
  strncpy(state->status_text, "Scanning directories...",
          sizeof(state->status_text) - 1);
  SDL_SetAtomicInt(&state->should_update_ui, 1);
  pthread_mutex_unlock(&state->mutex);

  char *media_dir = read_config_media_directory();
  if (!media_dir) {
    pthread_mutex_lock(&state->mutex);
    state->status = STATUS_ERROR;
    strncpy(state->status_text, "No media directory configured",
            sizeof(state->status_text) - 1);
    SDL_SetAtomicInt(&state->should_update_ui, 1);
    pthread_mutex_unlock(&state->mutex);
    return NULL;
  }

  state->file_list = scan_directory(media_dir);
  free(media_dir);

  if (!state->file_list || state->file_list->count == 0) {
    pthread_mutex_lock(&state->mutex);
    state->status = STATUS_IDLE;
    strncpy(state->status_text, "No media files found",
            sizeof(state->status_text) - 1);
    SDL_SetAtomicInt(&state->should_update_ui, 1);
    pthread_mutex_unlock(&state->mutex);
    return NULL;
  }

  pthread_mutex_lock(&state->mutex);
  state->status = STATUS_PROCESSING;
  state->total_files = state->file_list->count;
  state->processed_files = 0;
  state->failed_files = 0;
  state->progress = 0.0f;
  pthread_mutex_unlock(&state->mutex);

  if (!db_begin_transaction(state->db)) {
    pthread_mutex_lock(&state->mutex);
    state->status = STATUS_ERROR;
    strncpy(state->status_text, "Failed to start database transaction",
            sizeof(state->status_text) - 1);
    SDL_SetAtomicInt(&state->should_update_ui, 1);
    pthread_mutex_unlock(&state->mutex);
    return NULL;
  }

  pthread_t threads[THREAD_POOL_SIZE];

  for (int i = 0; i < THREAD_POOL_SIZE; i++) {
    WorkerThreadData *data = malloc(sizeof(WorkerThreadData));
    data->state = state;
    data->thread_id = i;

    pthread_create(&threads[i], NULL, worker_thread_func, data);
  }

  for (int i = 0; i < THREAD_POOL_SIZE; i++) {
    pthread_join(threads[i], NULL);
  }

  if (!db_commit_transaction(state->db)) {
    pthread_mutex_lock(&state->mutex);
    state->status = STATUS_ERROR;
    strncpy(state->status_text, "Failed to commit database changes",
            sizeof(state->status_text) - 1);
    SDL_SetAtomicInt(&state->should_update_ui, 1);
    pthread_mutex_unlock(&state->mutex);

    if (state->file_list) {
      file_list_free(state->file_list);
      state->file_list = NULL;
    }

    return NULL;
  }

  pthread_mutex_lock(&state->mutex);

  if (state->file_list) {
    file_list_free(state->file_list);
    state->file_list = NULL;
  }

  state->status = STATUS_COMPLETE;
  if (state->failed_files > 0) {
    snprintf(state->status_text, sizeof(state->status_text),
             "Completed with %d errors", state->failed_files);
  } else {
    strncpy(state->status_text, "Processing complete",
            sizeof(state->status_text) - 1);
  }
  state->progress = 100.0f;
  SDL_SetAtomicInt(&state->should_update_ui, 1);
  pthread_mutex_unlock(&state->mutex);

  return NULL;
}

/**
 * Start the media processing.
 * @param state The ProcessorState pointer.
 * @param media_dir The media directory path.
 * @return true on success, false on failure.
 */
bool processor_start(ProcessorState *state, const char *media_dir) {
  if (state->status != STATUS_IDLE) {
    return false;
  }

  if (!write_config_media_directory(media_dir)) {
    return false;
  }

  pthread_t scanner_thread;
  pthread_create(&scanner_thread, NULL, scanner_thread_func, state);
  pthread_detach(scanner_thread);

  return true;
}

/**
 * Stop the media processing.
 * @param state The ProcessorState pointer.
 */
void processor_stop(ProcessorState *state) {
  pthread_mutex_lock(&state->mutex);
  state->stop_requested = true;
  pthread_mutex_unlock(&state->mutex);

  pthread_cond_broadcast(&state->cond);
}

/**
 * Update the processor status and reset the UI update flag.
 * @param state The ProcessorState pointer.
 */
void processor_update_status(ProcessorState *state) {
  SDL_SetAtomicInt(&state->should_update_ui, 0);
}
