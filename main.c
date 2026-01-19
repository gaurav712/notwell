/**
 * SDL_MAIN_USE_CALLBACKS makes SDL use the SDL_AppInit, SDL_AppEvent,
 * SDL_AppIterate, and SDL_AppQuit callbacks instead of the traditional main()
 */
#define SDL_MAIN_USE_CALLBACKS 1

#include "app_config.h"
#include "config.h"
#include "database.h"
#include "processor.h"
#include "ui.h"
#include "utils.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdlib.h>

static SDL_Window *window = NULL;
static SDL_Renderer *renderer = NULL;
static sqlite3 *db = NULL;
static UIState *ui = NULL;
static ProcessorState *processor = NULL;
static MediaList *media_list = NULL;

/**
 * Load media items from the database and update the UI.
 * @return true if media items were loaded, false otherwise
 */
static bool load_media_from_database(void) {
  media_list = db_load_all_media(db);
  if (media_list && media_list->count > 0) {
    SDL_Log("Loaded %d media items from database", media_list->count);
    ui_set_media_list(ui, media_list);
    ui_reload_thumbnails(ui);
    return true;
  }
  return false;
}

/**
 * Check for the configured media directory and start processing media files.
 * @return true if processing started successfully, false otherwise
 */
static bool check_and_process_media(void) {
  char *media_dir = read_config_media_directory();
  if (!media_dir) {
    SDL_Log("No media directory configured");
    return false;
  }

  if (!file_exists(media_dir)) {
    SDL_Log("Media directory does not exist: %s", media_dir);
    free(media_dir);
    return false;
  }

  bool result = processor_start(processor, media_dir);
  if (!result) {
    SDL_Log("Failed to start processor");
  }
  free(media_dir);

  return result;
}

/**
 * Check if the given file path points to a supported image file.
 * @param filepath The file path to check
 * @return true if the file is a supported image, false otherwise
 */
static bool is_image_file(const char *filepath) {
  const char *ext = strrchr(filepath, '.');
  if (!ext)
    return false;
  ext++;
  const char *image_exts[] = {"jpg", "jpeg", "png", "bmp", "tiff",
                              "tif", "gif",  "nef", "arw", "crw",
                              "dng", "cr2",  "orf", "rw2", NULL};
  for (int i = 0; image_exts[i]; i++) {
    if (SDL_strcasecmp(ext, image_exts[i]) == 0)
      return true;
  }
  return false;
}

SDL_AppResult SDL_AppInit(void **appstate, int argc, char *argv[]) {
  (void)appstate;
  SDL_SetAppMetadata(APP_NAME, APP_VERSION, APP_IDENTIFIER);

  if (!SDL_Init(SDL_INIT_VIDEO)) {
    SDL_Log("Couldn't initialize SDL: %s", SDL_GetError());
    return SDL_APP_FAILURE;
  }

  if (!SDL_CreateWindowAndRenderer(APP_NAME, 1280, 720, SDL_WINDOW_RESIZABLE,
                                   &window, &renderer)) {
    SDL_Log("Couldn't create window/renderer: %s", SDL_GetError());
    return SDL_APP_FAILURE;
  }

  if (argc > 1 && file_exists(argv[1]) && is_image_file(argv[1])) {
    ui = ui_init(window, renderer);
    if (!ui) {
      SDL_Log("Failed to initialize UI");
      return SDL_APP_FAILURE;
    }

    media_list = malloc(sizeof(MediaList));
    media_list->count = 1;
    media_list->capacity = 1;
    media_list->items = malloc(sizeof(MediaItem));
    memset(&media_list->items[0], 0, sizeof(MediaItem));
    strncpy(media_list->items[0].filepath, argv[1], PATH_MAX - 1);

    ui_set_media_list(ui, media_list);
    ui->single_file_mode = true;
    ui_enter_fullscreen(ui);

    return SDL_APP_CONTINUE;
  }

  char *db_path = get_media_db_path();
  if (!db_path) {
    SDL_Log("Failed to get database path");
    return SDL_APP_FAILURE;
  }

  char db_dir[PATH_MAX];
  strncpy(db_dir, db_path, PATH_MAX - 1);
  char *last_slash = strrchr(db_dir, '/');
  if (last_slash) {
    *last_slash = '\0';
    if (!ensure_directory_exists(db_dir)) {
      SDL_Log("Failed to create database directory: %s", db_dir);
      free(db_path);
      return SDL_APP_FAILURE;
    }
  }

  char *cache_dir = get_thumbnail_cache_path();
  if (cache_dir) {
    if (!ensure_directory_exists(cache_dir)) {
      SDL_Log("Failed to create cache directory: %s", cache_dir);
      free(db_path);
      free(cache_dir);
      return SDL_APP_FAILURE;
    }
    free(cache_dir);
  }

  db = db_open(db_path);
  free(db_path);

  if (!db) {
    SDL_Log("Failed to open database");
    return SDL_APP_FAILURE;
  }

  if (!db_init(db)) {
    SDL_Log("Failed to initialize database");
    return SDL_APP_FAILURE;
  }

  ui = ui_init(window, renderer);
  if (!ui) {
    SDL_Log("Failed to initialize UI");
    return SDL_APP_FAILURE;
  }

  processor = processor_init(db);
  if (!processor) {
    SDL_Log("Failed to initialize processor");
    return SDL_APP_FAILURE;
  }

  ui_set_processor(ui, processor);

  char *media_db_path = get_media_db_path();
  if (file_exists(media_db_path)) {
    if (load_media_from_database()) {
      free(media_db_path);
      return SDL_APP_CONTINUE;
    }
  }
  free(media_db_path);

  if (check_and_process_media()) {
    SDL_Log("Started media processing");
  }

  return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *event) {
  (void)appstate;
  if (event->type == SDL_EVENT_QUIT) {
    return SDL_APP_SUCCESS;
  }

  if (event->type == SDL_EVENT_KEY_DOWN) {
    if (ui) {
      if (event->key.key == SDLK_ESCAPE && ui->single_file_mode) {
        return SDL_APP_SUCCESS;
      }
      ui_handle_vim_key(ui, event->key.key);
    }
    return SDL_APP_CONTINUE;
  }

  if (event->type == SDL_EVENT_WINDOW_RESIZED) {
    if (ui) {
      ui_recalculate_grid(ui);
    }
  }

  return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void *appstate) {
  (void)appstate;
  SDL_SetRenderDrawColorFloat(renderer, BACKGROUND_COLOR,
                              SDL_ALPHA_OPAQUE_FLOAT);
  SDL_RenderClear(renderer);

  if (processor) {
    if (SDL_GetAtomicInt(&processor->should_update_ui)) {
      if (processor->status == STATUS_COMPLETE &&
          (!media_list || media_list->count == 0)) {
        media_list = db_load_all_media(db);
        if (media_list) {
          SDL_Log("Loaded %d media items after processing", media_list->count);
          ui_set_media_list(ui, media_list);
          ui_reload_thumbnails(ui);
        }
      }
      processor_update_status(processor);
    }
  }

  if (ui) {
    ui_render(ui);
  }

  return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void *appstate, SDL_AppResult result) {
  (void)appstate;
  (void)result;
  if (processor) {
    processor_stop(processor);
    processor_free(processor);
  }

  if (media_list) {
    media_list_free(media_list);
  }

  if (ui) {
    ui_free(ui);
  }

  if (db) {
    db_close(db);
  }
}
