#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "utils.h"
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

/**
 * Get the XDG configuration directory.
 * @return A newly allocated string with the config directory path, or NULL on
 * failure.
 */
char *get_xdg_config_dir(void) {
  const char *config_home = getenv("XDG_CONFIG_HOME");
  char *path;

  if (config_home && strlen(config_home) > 0) {
    path = malloc(strlen(config_home) + 1);
    strcpy(path, config_home);
  } else {
    const char *home = getenv("HOME");
    if (!home)
      return NULL;
    path = malloc(strlen(home) + strlen("/.config") + 1);
    sprintf(path, "%s/.config", home);
  }

  return path;
}

/**
 * Get the XDG cache directory.
 * @return A newly allocated string with the cache directory path, or NULL on
 * failure.
 */
char *get_xdg_cache_dir(void) {
  const char *cache_home = getenv("XDG_CACHE_HOME");
  char *path;

  if (cache_home && strlen(cache_home) > 0) {
    path = malloc(strlen(cache_home) + 1);
    strcpy(path, cache_home);
  } else {
    const char *home = getenv("HOME");
    if (!home)
      return NULL;
    path = malloc(strlen(home) + strlen("/.cache") + 1);
    sprintf(path, "%s/.cache", home);
  }

  return path;
}

/**
 * Get the application configuration file path.
 * @return A newly allocated string with the config file path, or NULL on
 * failure.
 */
char *get_config_path(void) {
  char *config_dir = get_xdg_config_dir();
  if (!config_dir)
    return NULL;

  char *path = malloc(strlen(config_dir) + strlen("/notwell/config") + 1);
  sprintf(path, "%s/notwell/config", config_dir);
  free(config_dir);

  return path;
}

/**
 * Get the media database file path.
 * @return A newly allocated string with the database file path, or NULL on
 * failure.
 */
char *get_media_db_path(void) {
  char *config_dir = get_xdg_config_dir();
  if (!config_dir)
    return NULL;

  char *path = malloc(strlen(config_dir) + strlen("/notwell/media.sqlite") + 1);
  sprintf(path, "%s/notwell/media.sqlite", config_dir);
  free(config_dir);

  return path;
}

/**
 * Get the thumbnail cache directory path.
 * @return A newly allocated string with the thumbnail cache path, or NULL on
 * failure.
 */
char *get_thumbnail_cache_path(void) {
  char *cache_dir = get_xdg_cache_dir();
  if (!cache_dir)
    return NULL;

  char *path = malloc(strlen(cache_dir) + strlen("/notwell/thumbnails") + 1);
  sprintf(path, "%s/notwell/thumbnails", cache_dir);
  free(cache_dir);

  return path;
}

/**
 * Ensure that a directory exists, creating it and its parents if necessary.
 * @param path The directory path to ensure.
 * @return true if the directory exists or was created successfully, false
 * otherwise.
 */
bool ensure_directory_exists(const char *path) {
  struct stat st;

  if (stat(path, &st) == 0) {
    return S_ISDIR(st.st_mode);
  }

  char *parent = malloc(strlen(path) + 1);
  strcpy(parent, path);

  char *last_slash = strrchr(parent, '/');
  if (last_slash && last_slash != parent) {
    *last_slash = '\0';
    if (!ensure_directory_exists(parent)) {
      free(parent);
      return false;
    }
  }

  free(parent);

  if (mkdir(path, 0755) != 0 && errno != EEXIST) {
    return false;
  }

  return true;
}

/**
 * Check if a file exists at the given path.
 * @param path The file path to check.
 * @return true if the file exists, false otherwise.
 */
bool file_exists(const char *path) {
  struct stat st;
  return (stat(path, &st) == 0);
}

/**
 * Check if the given file is a supported image format.
 * @param filename The filename to check.
 * @return true if the file is a supported image, false otherwise.
 */
bool is_supported_image(const char *filename) {
  const char *ext = strrchr(filename, '.');
  if (!ext)
    return false;

  const char *supported[] = {
      ".jpg", ".jpeg", ".png", ".gif", ".bmp", ".webp", ".tiff", ".tif", ".nef",
      ".cr2", ".crw",  ".dng", ".arw", ".raf", ".orf",  ".pef",  ".rw2", ".sr2",
      ".srf", ".mrw",  ".erf", ".kdc", ".dcr", ".mos",  NULL};

  for (int i = 0; supported[i] != NULL; i++) {
    if (strcasecmp(ext, supported[i]) == 0) {
      return true;
    }
  }

  return false;
}

/**
 * Check if the given file is a supported video format.
 * @param filename The filename to check.
 * @return true if the file is a supported video, false otherwise.
 */
bool is_supported_video(const char *filename) {
  const char *ext = strrchr(filename, '.');
  if (!ext)
    return false;

  const char *supported[] = {".mp4", ".mov", ".avi", ".mkv", ".webm",
                             ".flv", ".wmv", ".m4v", NULL};

  for (int i = 0; supported[i] != NULL; i++) {
    if (strcasecmp(ext, supported[i]) == 0) {
      return true;
    }
  }

  return false;
}

/**
 * Check if the given file has a RAW image format extension.
 * @param filename The filename to check.
 * @return true if the file is a RAW format, false otherwise.
 */
bool is_raw_format(const char *filename) {
  const char *ext = strrchr(filename, '.');
  if (!ext)
    return false;

  const char *raw_formats[] = {".nef", ".cr2", ".crw", ".dng", ".arw", ".raf",
                               ".orf", ".pef", ".rw2", ".sr2", ".srf", ".mrw",
                               ".erf", ".kdc", ".dcr", ".mos", NULL};

  for (int i = 0; raw_formats[i] != NULL; i++) {
    if (strcasecmp(ext, raw_formats[i]) == 0) {
      return true;
    }
  }

  return false;
}

/**
 * Check if a .nomedia file exists in the given directory.
 * @param dirpath The directory path to check.
 * @return true if a .nomedia file exists, false otherwise.
 */
bool has_nomedia_file(const char *dirpath) {
  char nomedia_path[PATH_MAX];
  snprintf(nomedia_path, sizeof(nomedia_path), "%s/.nomedia", dirpath);
  return file_exists(nomedia_path);
}
