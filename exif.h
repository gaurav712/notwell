#ifndef EXIF_H
#define EXIF_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  int64_t capture_time;
  int width;
  int height;
  char orientation;
} EXIFData;

int64_t get_capture_time_from_file(const char *filepath);
bool get_image_dimensions(const char *filepath, int *width, int *height);
bool extract_exif_data(const char *filepath, EXIFData *data);

#endif
