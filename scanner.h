#ifndef SCANNER_H
#define SCANNER_H

#include <SDL3/SDL.h>
#include <pthread.h>
#include <stdbool.h>

typedef struct {
  char **files;
  int count;
  int capacity;
} FileList;

typedef struct {
  const char *root_path;
  FileList *result;
  int error_count;
} ScanContext;

FileList *scan_directory(const char *root_path);
void file_list_free(FileList *list);

#endif
