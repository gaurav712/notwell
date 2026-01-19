#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include <SDL3/SDL.h>
#include <stdbool.h>

char *read_config_media_directory(void);
bool write_config_media_directory(const char *path);

#endif
