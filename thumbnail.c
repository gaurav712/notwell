#include "thumbnail.h"
#include "utils.h"
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <libraw/libraw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/**
 * Compute a simple hash for the given file path.
 * @param filepath The file path to hash.
 * @return A newly allocated string with the hash, or NULL on failure.
 */
static char *compute_file_hash(const char *filepath) {
  FILE *file = fopen(filepath, "rb");
  if (!file)
    return NULL;

  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  fseek(file, 0, SEEK_SET);

  unsigned char *data = malloc(size);
  fread(data, 1, size, file);
  fclose(file);

  unsigned int hash = 5381;
  for (long i = 0; i < size; i++) {
    hash = ((hash << 5) + hash) + data[i];
  }

  free(data);

  char *hash_str = malloc(32);
  snprintf(hash_str, 32, "%08x", hash);

  return hash_str;
}

/**
 * Check if the file has a RAW image format extension.
 * @param filename The filename to check.
 * @return true if the file is a RAW format, false otherwise.
 */
static bool generate_raw_thumbnail(const char *filepath,
                                   const char *output_path, int size) {
  (void)size;
  libraw_data_t *libraw = libraw_init(0);
  if (!libraw)
    return false;

  if (libraw_open_file(libraw, filepath) != LIBRAW_SUCCESS) {
    libraw_recycle(libraw);
    return false;
  }

  if (libraw_unpack_thumb(libraw) != LIBRAW_SUCCESS) {
    libraw_recycle(libraw);
    return false;
  }

  FILE *thumb_file = fopen(output_path, "wb");
  if (!thumb_file) {
    libraw_recycle(libraw);
    return false;
  }

  int thumb_len = libraw->thumbnail.tlength;
  unsigned char *thumb_data = (unsigned char *)libraw->thumbnail.thumb;

  if (thumb_data && thumb_len > 0) {
    fwrite(thumb_data, 1, thumb_len, thumb_file);
  }

  fclose(thumb_file);
  libraw_recycle(libraw);

  return file_exists(output_path);
}

/**
 * Generate a standard thumbnail for the given image file.
 * @param filepath The input image file path.
 * @param output_path The output thumbnail file path.
 * @param size The maximum size (width or height) of the thumbnail.
 * @return true on success, false on failure.
 */
static bool generate_standard_thumbnail(const char *filepath,
                                        const char *output_path, int size) {
  SDL_Surface *original = IMG_Load(filepath);
  if (!original) {
    original = SDL_LoadBMP(filepath);
    if (!original)
      return false;
  }

  int orig_w = original->w;
  int orig_h = original->h;
  int thumb_w, thumb_h;

  if (orig_w > orig_h) {
    thumb_w = size;
    thumb_h = (orig_h * size) / orig_w;
  } else {
    thumb_h = size;
    thumb_w = (orig_w * size) / orig_h;
  }

  if (thumb_w < 1)
    thumb_w = 1;
  if (thumb_h < 1)
    thumb_h = 1;

  SDL_Surface *scaled =
      SDL_CreateSurface(thumb_w, thumb_h, SDL_PIXELFORMAT_RGB24);
  if (!scaled) {
    SDL_DestroySurface(original);
    return false;
  }

  SDL_Rect src_rect = {0, 0, orig_w, orig_h};
  SDL_Rect dst_rect = {0, 0, thumb_w, thumb_h};
  SDL_BlitSurfaceScaled(original, &src_rect, scaled, &dst_rect,
                        SDL_SCALEMODE_LINEAR);

  bool success = IMG_SaveJPG(scaled, output_path, 85);

  SDL_DestroySurface(scaled);
  SDL_DestroySurface(original);

  return success && file_exists(output_path);
}

/**
 * Generate a thumbnail for the given image file.
 * @param filepath The input image file path.
 * @param output_path The output thumbnail file path.
 * @param size The maximum size (width or height) of the thumbnail.
 * @return true on success, false on failure.
 */
bool generate_thumbnail(const char *filepath, const char *output_path,
                        int size) {
  const char *filename = strrchr(filepath, '/');
  if (!filename)
    filename = filepath;
  else
    filename++;

  if (is_raw_format(filename)) {
    return generate_raw_thumbnail(filepath, output_path, size);
  } else {
    return generate_standard_thumbnail(filepath, output_path, size);
  }
}

/**
 * Check if a thumbnail exists for the given file.
 * @param filepath The thumbnail file path.
 * @return true if the thumbnail exists, false otherwise.
 */
bool thumbnail_exists(const char *filepath) { return file_exists(filepath); }

/**
 * Get the thumbnail path for a given file.
 * @param filepath The input file path.
 * @return A newly allocated string with the thumbnail path, or NULL on failure.
 */
char *get_thumbnail_path_for_file(const char *filepath) {
  char *cache_dir = get_thumbnail_cache_path();
  if (!cache_dir)
    return NULL;

  if (!ensure_directory_exists(cache_dir)) {
    free(cache_dir);
    return NULL;
  }

  char *hash = compute_file_hash(filepath);
  if (!hash) {
    free(cache_dir);
    return NULL;
  }

  char *ext = ".jpg";
  const char *filename = strrchr(filepath, '/');
  if (filename)
    filename++;
  else
    filename = filepath;

  if (is_raw_format(filename)) {
    ext = ".jpg";
  } else if (strstr(filename, ".png")) {
    ext = ".png";
  }

  char *thumb_path = malloc(strlen(cache_dir) + strlen(hash) + 5);
  sprintf(thumb_path, "%s/%s%s", cache_dir, hash, ext);

  free(hash);
  free(cache_dir);

  return thumb_path;
}
