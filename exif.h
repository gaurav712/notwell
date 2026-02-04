#ifndef EXIF_H
#define EXIF_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  int64_t capture_time;
  int32_t width;
  int32_t height;
  char orientation;
} EXIFData;

int64_t get_capture_time_from_file(const char *filepath);
bool get_image_dimensions(const char *filepath, int32_t *width, int32_t *height);
bool extract_exif_data(const char *filepath, EXIFData *data);

#endif
