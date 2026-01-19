#ifndef PROCESSOR_H
#define PROCESSOR_H

#include "database.h"
#include "scanner.h"
#include <SDL3/SDL.h>
#include <pthread.h>
#include <stdbool.h>

typedef enum {
  STATUS_IDLE,
  STATUS_SCANNING,
  STATUS_PROCESSING,
  STATUS_COMPLETE,
  STATUS_ERROR
} ProcessingStatus;

typedef struct {
  ProcessingStatus status;
  int total_files;
  int processed_files;
  int failed_files;
  char status_text[256];
  float progress;

  FileList *file_list;
  sqlite3 *db;

  pthread_mutex_t mutex;
  pthread_cond_t cond;
  volatile bool stop_requested;

  SDL_AtomicInt should_update_ui;
} ProcessorState;

typedef struct {
  ProcessorState *state;
  int thread_id;
} WorkerThreadData;

ProcessorState *processor_init(sqlite3 *db);
void processor_free(ProcessorState *state);
bool processor_start(ProcessorState *state, const char *media_dir);
void processor_stop(ProcessorState *state);
void processor_update_status(ProcessorState *state);

#endif
