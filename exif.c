#define _XOPEN_SOURCE
#include "exif.h"
#include "utils.h"
#include <libexif/exif-data.h>
#include <libraw/libraw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#undef _XOPEN_SOURCE

/**
 * Get the capture time from a JPEG file's EXIF data.
 * @param filepath The file path to the JPEG image.
 * @return The capture time as a Unix timestamp, or 0 if not found.
 */
static int64_t get_capture_time_from_jpeg(const char *filepath) {
  ExifData *exif = exif_data_new_from_file(filepath);
  if (!exif) {
    return 0;
  }

  ExifEntry *entry = exif_content_get_entry(exif->ifd[EXIF_IFD_EXIF],
                                            EXIF_TAG_DATE_TIME_ORIGINAL);

  int64_t timestamp = 0;

  if (entry) {
    char buf[1024];
    exif_entry_get_value(entry, buf, sizeof(buf));

    struct tm tm = {0};
    if (strptime(buf, "%Y:%m:%d %H:%M:%S", &tm)) {
      timestamp = (int64_t)mktime(&tm);
    }
  } else {
    entry = exif_content_get_entry(exif->ifd[EXIF_IFD_EXIF],
                                   EXIF_TAG_DATE_TIME_DIGITIZED);

    if (entry) {
      char buf[1024];
      exif_entry_get_value(entry, buf, sizeof(buf));

      struct tm tm = {0};
      if (strptime(buf, "%Y:%m:%d %H:%M:%S", &tm)) {
        timestamp = (int64_t)mktime(&tm);
      }
    }
  }

  exif_data_unref(exif);
  return timestamp;
}

/**
 * Get the capture time from a RAW image file's metadata.
 * @param filepath The file path to the RAW image.
 * @return The capture time as a Unix timestamp, or 0 if not found.
 */
static int64_t get_capture_time_from_raw(const char *filepath) {
  libraw_data_t *libraw = libraw_init(0);
  if (!libraw)
    return 0;

  if (libraw_open_file(libraw, filepath) != LIBRAW_SUCCESS) {
    libraw_recycle(libraw);
    return 0;
  }

  libraw_imgother_t *other = libraw_get_imgother(libraw);
  int64_t timestamp = (int64_t)other->timestamp;

  libraw_recycle(libraw);
  return timestamp;
}

/**
 * Get image dimensions from a RAW image file.
 * @param filepath The file path to the RAW image.
 * @param width Pointer to store the width.
 * @param height Pointer to store the height.
 * @return true on success, false on failure.
 */
static bool get_dimensions_from_raw(const char *filepath, int32_t *width,
                                    int32_t *height) {
  libraw_data_t *libraw = libraw_init(0);
  if (!libraw)
    return false;

  int32_t ret = libraw_open_file(libraw, filepath);

  if (ret != LIBRAW_SUCCESS) {
    libraw_recycle(libraw);
    return false;
  }

  *width = libraw_get_iwidth(libraw);
  *height = libraw_get_iheight(libraw);

  libraw_recycle(libraw);
  return (*width > 0 && *height > 0);
}

/**
 * Get image dimensions from a JPEG file's EXIF data.
 * @param filepath The file path to the JPEG image.
 * @param width Pointer to store the width.
 * @param height Pointer to store the height.
 * @return true on success, false on failure.
 */
static bool get_dimensions_from_jpeg(const char *filepath, int32_t *width,
                                     int32_t *height) {
  FILE *file = fopen(filepath, "rb");
  if (!file)
    return false;

  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  fseek(file, 0, SEEK_SET);

  unsigned char *data = malloc(size);
  fread(data, 1, size, file);
  fclose(file);

  *width = 0;
  *height = 0;

  int32_t i = 2;
  while (i < size - 8) {
    if (data[i] == 0xFF && data[i + 1] == 0xC0) {
      *height = (data[i + 5] << 8) | data[i + 6];
      *width = (data[i + 7] << 8) | data[i + 8];
      break;
    }
    if (data[i] == 0xFF && data[i + 1] == 0xC2) {
      *height = (data[i + 5] << 8) | data[i + 6];
      *width = (data[i + 7] << 8) | data[i + 8];
      break;
    }
    i += 2 + ((data[i + 2] << 8) | data[i + 3]);
  }

  free(data);
  return (*width > 0 && *height > 0);
}

/**
 * Check if the file has a RAW image format extension.
 * @param filename The filename to check.
 * @return true if the file is a RAW format, false otherwise.
 */
int64_t get_capture_time_from_file(const char *filepath) {
  const char *filename = strrchr(filepath, '/');
  if (!filename)
    filename = filepath;
  else
    filename++;

  if (is_raw_format(filename)) {
    return get_capture_time_from_raw(filepath);
  } else {
    return get_capture_time_from_jpeg(filepath);
  }
}

/**
 * Get image dimensions from a file.
 * @param filepath The file path to the image.
 * @param width Pointer to store the width.
 * @param height Pointer to store the height.
 * @return true on success, false on failure.
 */
bool get_image_dimensions(const char *filepath, int32_t *width, int32_t *height) {
  const char *filename = strrchr(filepath, '/');
  if (!filename)
    filename = filepath;
  else
    filename++;

  if (is_raw_format(filename)) {
    return get_dimensions_from_raw(filepath, width, height);
  } else {
    return get_dimensions_from_jpeg(filepath, width, height);
  }
}

/**
 * Extract EXIF data from an image file.
 * @param filepath The file path to the image.
 * @param data Pointer to EXIFData structure to fill.
 * @return true on success, false on failure.
 */
bool extract_exif_data(const char *filepath, EXIFData *data) {
  memset(data, 0, sizeof(EXIFData));

  data->capture_time = get_capture_time_from_file(filepath);

  if (!get_image_dimensions(filepath, &data->width, &data->height)) {
    data->width = 0;
    data->height = 0;
  }

  data->orientation = 1;

  return true;
}
