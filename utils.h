#ifndef UTILS_H
#define UTILS_H

#include <SDL3/SDL.h>
#include <stdbool.h>

char *get_xdg_config_dir(void);
char *get_xdg_cache_dir(void);
char *get_config_path(void);
char *get_media_db_path(void);
char *get_thumbnail_cache_path(void);
bool ensure_directory_exists(const char *path);
bool file_exists(const char *path);
bool is_supported_image(const char *filename);
bool is_supported_video(const char *filename);
bool is_raw_format(const char *filename);
bool has_nomedia_file(const char *dirpath);

#endif
