#define _POSIX_C_SOURCE 200809L
#include "app_config.h"
#include "utils.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

/**
 * Read the configured media directory from the config file.
 * @return A newly allocated string with the media directory path, or NULL on
 * failure.
 */
char *read_config_media_directory(void) {
  char *config_path = get_config_path();
  if (!config_path)
    return NULL;

  FILE *file = fopen(config_path, "r");
  if (!file) {
    free(config_path);
    return NULL;
  }

  char *line = NULL;
  size_t len = 0;
  ssize_t read;

  char *media_dir = NULL;
  if ((read = getline(&line, &len, file)) != -1) {
    if (line[read - 1] == '\n') {
      line[read - 1] = '\0';
    }
    media_dir = strdup(line);
  }

  free(line);
  fclose(file);
  free(config_path);

  return media_dir;
}

/**
 * Write the configured media directory to the config file.
 * @param path The media directory path to write.
 * @return true on success, false on failure.
 */
bool write_config_media_directory(const char *path) {
  char *config_dir = get_xdg_config_dir();
  if (!config_dir)
    return false;

  char app_config_dir[PATH_MAX];
  snprintf(app_config_dir, sizeof(app_config_dir), "%s/notwell", config_dir);
  free(config_dir);

  if (!ensure_directory_exists(app_config_dir)) {
    return false;
  }

  char *config_path = get_config_path();
  if (!config_path)
    return false;

  FILE *file = fopen(config_path, "w");
  if (!file) {
    free(config_path);
    return false;
  }

  fprintf(file, "%s\n", path);
  fclose(file);
  free(config_path);

  return true;
}
