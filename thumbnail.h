#ifndef THUMBNAIL_H
#define THUMBNAIL_H

#include <SDL3/SDL.h>
#include <stdbool.h>

bool generate_thumbnail(const char *filepath, const char *output_path,
                        int size);
bool thumbnail_exists(const char *filepath);
char *get_thumbnail_path_for_file(const char *filepath);

#endif
