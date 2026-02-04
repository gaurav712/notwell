#define _POSIX_C_SOURCE 200809L
#include "scanner.h"
#include "utils.h"
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

/**
 * Recursively scan a directory for supported media files.
 * @param path The directory path to scan.
 * @param list The FileList to populate with found files.
 * @param error_count Pointer to an integer to count errors.
 */
static void scan_recursive(const char *path, FileList *list, int32_t *error_count) {
  DIR *dir = opendir(path);
  if (!dir) {
    (*error_count)++;
    return;
  }

  struct dirent *entry;
  while ((entry = readdir(dir)) != NULL) {
    if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
      continue;
    }

    char full_path[PATH_MAX];
    snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);

    struct stat statbuf;
    if (stat(full_path, &statbuf) != 0) {
      (*error_count)++;
      continue;
    }

    if (S_ISDIR(statbuf.st_mode)) {
      if (has_nomedia_file(full_path)) {
        continue;
      }
      scan_recursive(full_path, list, error_count);
    } else if (S_ISREG(statbuf.st_mode)) {
      if (is_supported_image(entry->d_name) ||
          is_supported_video(entry->d_name)) {
        if (list->count >= list->capacity) {
          list->capacity *= 2;
          list->files = realloc(list->files, sizeof(char *) * list->capacity);
        }

        list->files[list->count] = strdup(full_path);
        list->count++;
      }
    }
  }

  closedir(dir);
}

/**
 * Scan a directory for supported media files.
 * @param root_path The root directory path to scan.
 * @return A FileList containing found media files, or NULL on failure.
 */
FileList *scan_directory(const char *root_path) {
  if (!file_exists(root_path)) {
    SDL_Log("Directory does not exist: %s", root_path);
    return NULL;
  }

  FileList *list = malloc(sizeof(FileList));
  list->capacity = 100;
  list->files = malloc(sizeof(char *) * list->capacity);
  list->count = 0;

  int32_t error_count = 0;
  scan_recursive(root_path, list, &error_count);

  if (error_count > 0) {
    SDL_Log("Scan completed with %d errors", error_count);
  }

  SDL_Log("Found %d media files", list->count);
  return list;
}

/**
 * Free a FileList and its contents.
 * @param list The FileList to free.
 */
void file_list_free(FileList *list) {
  if (list) {
    for (int32_t i = 0; i < list->count; i++) {
      free(list->files[i]);
    }
    free(list->files);
    free(list);
  }
}
