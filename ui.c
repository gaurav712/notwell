#include "ui.h"
#include "config.h"
#include "exif.h"
#include "utils.h"
#include <SDL3/SDL_keycode.h>
#include <SDL3_image/SDL_image.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <libraw/libraw.h>
#include <linux/limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *font_paths[] = {
    "/usr/share/fonts/TTF/DejaVuSans.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/TTF/LiberationSans-Regular.ttf",
    "/usr/share/fonts/liberation-sans/LiberationSans-Regular.ttf",
    "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
    NULL};

/**
 * Load a system font from common font paths.
 * @param size The font size.
 * @return A pointer to the loaded TTF_Font, or NULL on failure.
 */
static TTF_Font *load_system_font(float size) {
  for (int32_t i = 0; font_paths[i] != NULL; i++) {
    if (file_exists(font_paths[i])) {
      TTF_Font *font = TTF_OpenFont(font_paths[i], size);
      if (font)
        return font;
    }
  }
  return NULL;
}

/**
 * Initialize the UI state.
 * @param window The SDL_Window pointer.
 * @param renderer The SDL_Renderer pointer.
 * @return A pointer to the initialized UIState, or NULL on failure.
 */
UIState *ui_init(SDL_Window *window, SDL_Renderer *renderer) {
  UIState *ui = malloc(sizeof(UIState));
  memset(ui, 0, sizeof(UIState));

  ui->window = window;
  ui->renderer = renderer;
  ui->media_list = NULL;
  ui->processor = NULL;

  ui->scroll_offset = 0;
  ui->cell_size = THUMBNAIL_SIZE + 20;
  ui->cell_padding = 10;
  ui->grid_offset_x = 0;

  int32_t window_width, window_height;
  SDL_GetWindowSize(window, &window_width, &window_height);
  ui_recalculate_grid(ui);

  ui->thumbnail_textures = NULL;
  ui->thumbnail_loaded = NULL;
  ui->texture_count = 0;

  ui->loading_texture = NULL;
  ui->error_texture = NULL;

  ui->selected_index = 0;
  ui->is_fullscreen = false;
  ui->fullscreen_texture = NULL;
  ui->show_exif_overlay = false;
  ui->single_file_mode = false;

  ui->zoom_level = 1.0f;
  ui->pan_x = 0.0f;
  ui->pan_y = 0.0f;
  ui->fullres_texture = NULL;
  ui->fullres_loaded = false;

  ui->total_media_count = 0;
  ui->loaded_start_index = 0;
  ui->loaded_end_index = 0;

  if (!TTF_Init()) {
    SDL_Log("Failed to initialize SDL_ttf: %s", SDL_GetError());
  }

  ui->font = load_system_font(18.0f);
  ui->font_small = load_system_font(14.0f);

  if (!ui->font) {
    SDL_Log("Warning: Could not load any system font");
  }

  pthread_mutex_init(&ui->thumbnail_mutex, NULL);
  ui->viewport_dirty = true;
  ui->viewport_start_index = 0;
  ui->viewport_end_index = 0;

  return ui;
}

/**
 * Free the UI state and associated resources.
 * @param ui The UIState pointer to free.
 */
void ui_free(UIState *ui) {
  if (ui) {
    if (ui->thumbnail_textures) {
      for (int32_t i = 0; i < ui->texture_count; i++) {
        if (ui->thumbnail_textures[i]) {
          SDL_DestroyTexture(ui->thumbnail_textures[i]);
        }
      }
      free(ui->thumbnail_textures);
    }
    if (ui->thumbnail_loaded) {
      free(ui->thumbnail_loaded);
    }
    if (ui->loading_texture) {
      SDL_DestroyTexture(ui->loading_texture);
    }
    if (ui->error_texture) {
      SDL_DestroyTexture(ui->error_texture);
    }
    if (ui->fullscreen_texture) {
      SDL_DestroyTexture(ui->fullscreen_texture);
    }
    if (ui->fullres_texture) {
      SDL_DestroyTexture(ui->fullres_texture);
    }
    if (ui->font) {
      TTF_CloseFont(ui->font);
    }
    if (ui->font_small) {
      TTF_CloseFont(ui->font_small);
    }
    TTF_Quit();
    pthread_mutex_destroy(&ui->thumbnail_mutex);
    free(ui);
  }
}

/**
 * Set the media list for the UI.
 * @param ui The UIState pointer.
 * @param list The MediaList pointer.
 */
void ui_set_media_list(UIState *ui, MediaList *list) {
  ui->media_list = list;
  ui->scroll_offset = 0;
  ui->selected_index = 0;
}

/**
 * Set the processor state for the UI.
 * @param ui The UIState pointer.
 * @param processor The ProcessorState pointer.
 */
void ui_set_processor(UIState *ui, ProcessorState *processor) {
  ui->processor = processor;
}

/**
 * Check if the file has a RAW image format extension.
 * @param filename The filename to check.
 * @return true if the file is a RAW format, false otherwise.
 */
static SDL_Surface *load_raw_surface(const char *path) {
  libraw_data_t *libraw = libraw_init(0);
  if (!libraw)
    return NULL;

  if (libraw_open_file(libraw, path) != LIBRAW_SUCCESS) {
    libraw_recycle(libraw);
    return NULL;
  }

  if (libraw_unpack(libraw) != LIBRAW_SUCCESS) {
    libraw_recycle(libraw);
    return NULL;
  }

  if (libraw_dcraw_process(libraw) != LIBRAW_SUCCESS) {
    libraw_recycle(libraw);
    return NULL;
  }

  libraw_processed_image_t *img = libraw_dcraw_make_mem_image(libraw, NULL);
  if (!img) {
    libraw_recycle(libraw);
    return NULL;
  }

  SDL_Surface *surface =
      SDL_CreateSurface(img->width, img->height, SDL_PIXELFORMAT_RGB24);
  if (surface) {
    memcpy(surface->pixels, img->data, img->width * img->height * 3);
  }

  libraw_dcraw_clear_mem(img);
  libraw_recycle(libraw);

  return surface;
}

/**
 * Check if the file has a RAW image format extension.
 * @param filename The filename to check.
 * @return true if the file is a RAW format, false otherwise.
 */
static SDL_Surface *load_surface_from_file(const char *path) {
  const char *filename = strrchr(path, '/');
  if (filename)
    filename++;
  else
    filename = path;

  if (is_raw_format(filename)) {
    return load_raw_surface(path);
  }

  SDL_Surface *surface = IMG_Load(path);
  if (surface)
    return surface;

  return SDL_LoadBMP(path);
}

/**
 * Load a single thumbnail texture for the given index.
 * @param ui The UIState pointer.
 * @param index The index of the media item.
 */
static void load_single_thumbnail(UIState *ui, int32_t index) {
  if (index < 0 || index >= ui->texture_count)
    return;

  if (ui->thumbnail_textures[index]) {
    SDL_DestroyTexture(ui->thumbnail_textures[index]);
    ui->thumbnail_textures[index] = NULL;
  }

  MediaItem *item = &ui->media_list->items[index];

  if (item->thumbnail_path[0] != '\0' && file_exists(item->thumbnail_path)) {
    SDL_Surface *surface = load_surface_from_file(item->thumbnail_path);

    if (!surface) {
      surface = SDL_LoadBMP(item->thumbnail_path);
    }

    if (surface) {
      int32_t thumb_size = ui->cell_size - ui->cell_padding;
      int32_t orig_w = surface->w;
      int32_t orig_h = surface->h;
      float scale = (float)thumb_size / (orig_w > orig_h ? orig_w : orig_h);
      int32_t scaled_w = (int)(orig_w * scale);
      int32_t scaled_h = (int)(orig_h * scale);
      if (scaled_w < 1)
        scaled_w = 1;
      if (scaled_h < 1)
        scaled_h = 1;

      SDL_Surface *scaled =
          SDL_CreateSurface(scaled_w, scaled_h, SDL_PIXELFORMAT_RGB24);
      if (scaled) {
        SDL_Rect src_rect = {0, 0, orig_w, orig_h};
        SDL_Rect dst_rect = {0, 0, scaled_w, scaled_h};
        SDL_BlitSurfaceScaled(surface, &src_rect, scaled, &dst_rect,
                              SDL_SCALEMODE_LINEAR);

        pthread_mutex_lock(&ui->thumbnail_mutex);
        ui->thumbnail_textures[index] =
            SDL_CreateTextureFromSurface(ui->renderer, scaled);
        ui->thumbnail_loaded[index] = true;
        pthread_mutex_unlock(&ui->thumbnail_mutex);

        SDL_DestroySurface(scaled);
      }
      SDL_DestroySurface(surface);
    }
  }

  ui->thumbnail_loaded[index] = true;
}

/**
 * Reload all thumbnails in the UI.
 * @param ui The UIState pointer.
 */
void ui_reload_thumbnails(UIState *ui) {
  if (!ui->media_list)
    return;

  pthread_mutex_lock(&ui->thumbnail_mutex);

  if (ui->thumbnail_textures) {
    for (int32_t i = 0; i < ui->texture_count; i++) {
      if (ui->thumbnail_textures[i]) {
        SDL_DestroyTexture(ui->thumbnail_textures[i]);
      }
    }
    free(ui->thumbnail_textures);
  }

  if (ui->thumbnail_loaded) {
    free(ui->thumbnail_loaded);
  }

  ui->texture_count = ui->media_list->count;
  ui->thumbnail_textures = calloc(ui->texture_count, sizeof(SDL_Texture *));
  ui->thumbnail_loaded = calloc(ui->texture_count, sizeof(bool));

  pthread_mutex_unlock(&ui->thumbnail_mutex);

  ui_update_viewport(ui);
}

/**
 * Recalculate the grid layout based on the current window size.
 * @param ui The UIState pointer.
 */
void ui_recalculate_grid(UIState *ui) {
  int32_t window_width, window_height;
  SDL_GetWindowSize(ui->window, &window_width, &window_height);

  int32_t min_padding = 10;
  int32_t max_thumb_size = 400;
  int32_t min_thumb_size = 150;

  int32_t target_columns = 6;
  int32_t available_width = window_width - (target_columns + 1) * min_padding;
  int32_t cell_size = available_width / target_columns;

  if (cell_size > max_thumb_size + min_padding)
    cell_size = max_thumb_size + min_padding;
  if (cell_size < min_thumb_size + min_padding)
    cell_size = min_thumb_size + min_padding;

  int32_t old_cell_size = ui->cell_size;
  ui->cell_size = cell_size;
  ui->cell_padding = min_padding;

  int32_t grid_width = ui->cell_size + ui->cell_padding;
  ui->grid_columns = window_width / grid_width;
  if (ui->grid_columns < 1)
    ui->grid_columns = 1;

  int32_t total_grid_width = ui->grid_columns * grid_width;
  ui->grid_offset_x = (window_width - total_grid_width) / 2;
  if (ui->grid_offset_x < 0)
    ui->grid_offset_x = 0;

  if (ui->cell_size != old_cell_size && ui->thumbnail_loaded) {
    for (int32_t i = 0; i < ui->texture_count; i++) {
      if (ui->thumbnail_textures[i]) {
        SDL_DestroyTexture(ui->thumbnail_textures[i]);
        ui->thumbnail_textures[i] = NULL;
      }
      ui->thumbnail_loaded[i] = false;
    }
  }

  ui->viewport_dirty = true;
  ui_update_viewport(ui);
}

/**
 * Update the viewport and load visible thumbnails.
 * @param ui The UIState pointer.
 */
void ui_update_viewport(UIState *ui) {
  if (!ui->media_list || ui->media_list->count == 0)
    return;

  int32_t window_width, window_height;
  SDL_GetWindowSize(ui->window, &window_width, &window_height);

  int32_t grid_width = ui->cell_size + ui->cell_padding;
  int32_t rows_visible = (window_height + grid_width - 1) / grid_width;

  int32_t start_row = ui->scroll_offset / grid_width;
  int32_t end_row = start_row + rows_visible + 2;

  int32_t total_rows =
      (ui->media_list->count + ui->grid_columns - 1) / ui->grid_columns;
  if (end_row > total_rows)
    end_row = total_rows;

  ui->viewport_start_index = start_row * ui->grid_columns;
  ui->viewport_end_index = end_row * ui->grid_columns;

  if (ui->viewport_end_index > ui->media_list->count) {
    ui->viewport_end_index = ui->media_list->count;
  }

  for (int32_t i = ui->viewport_start_index; i < ui->viewport_end_index; i++) {
    if (!ui->thumbnail_loaded[i]) {
      load_single_thumbnail(ui, i);
    }
  }
}

/**
 * Handle scroll input to update the scroll offset.
 * @param ui The UIState pointer.
 * @param scroll_y The scroll amount in the Y direction.
 */
void ui_handle_scroll(UIState *ui, int32_t scroll_y) {
  ui->scroll_offset += scroll_y;

  if (ui->scroll_offset < 0) {
    ui->scroll_offset = 0;
  }

  if (ui->media_list) {
    int32_t total_rows =
        (ui->media_list->count + ui->grid_columns - 1) / ui->grid_columns;
    int32_t max_scroll = total_rows * (ui->cell_size + ui->cell_padding);

    int32_t window_width, window_height;
    SDL_GetWindowSize(ui->window, &window_width, &window_height);

    int32_t max_allowed = max_scroll - window_height;
    if (max_allowed < 0)
      max_allowed = 0;

    if (ui->scroll_offset > max_allowed) {
      ui->scroll_offset = max_allowed;
    }
  }

  ui_update_viewport(ui);
}

/**
 * Scroll the UI to ensure the selected item is visible.
 * @param ui The UIState pointer.
 */
void ui_scroll_to_selection(UIState *ui) {
  if (!ui->media_list || ui->media_list->count == 0)
    return;

  if (ui->selected_index < 0)
    ui->selected_index = 0;
  if (ui->selected_index >= ui->media_list->count)
    ui->selected_index = ui->media_list->count - 1;

  int32_t row = ui->selected_index / ui->grid_columns;
  int32_t cell_top = row * (ui->cell_size + ui->cell_padding);
  int32_t cell_bottom = cell_top + ui->cell_size;

  int32_t window_height;
  SDL_GetWindowSize(ui->window, NULL, &window_height);

  if (cell_top < ui->scroll_offset) {
    ui->scroll_offset = cell_top;
  } else if (cell_bottom > ui->scroll_offset + window_height) {
    ui->scroll_offset = cell_bottom - window_height;
  }

  ui_update_viewport(ui);
}

/**
 * Enter fullscreen mode for the selected media item.
 * @param ui The UIState pointer.
 */
void ui_enter_fullscreen(UIState *ui) {
  if (!ui->media_list || ui->media_list->count == 0)
    return;

  ui->is_fullscreen = true;
  ui->show_exif_overlay = false;
  ui->zoom_level = 1.0f;
  ui->pan_x = 0.0f;
  ui->pan_y = 0.0f;
  ui->fullres_loaded = false;

  if (ui->fullscreen_texture) {
    SDL_DestroyTexture(ui->fullscreen_texture);
    ui->fullscreen_texture = NULL;
  }
  if (ui->fullres_texture) {
    SDL_DestroyTexture(ui->fullres_texture);
    ui->fullres_texture = NULL;
  }

  ui_load_fullscreen_image(ui);
}

/**
 * Load the fullscreen image texture based on the current zoom level.
 * @param ui The UIState pointer.
 */
void ui_load_fullscreen_image(UIState *ui) {
  if (!ui->media_list || ui->media_list->count == 0)
    return;
  if (ui->selected_index < 0 || ui->selected_index >= ui->media_list->count)
    return;

  int32_t window_w, window_h;
  SDL_GetWindowSize(ui->window, &window_w, &window_h);

  MediaItem *item = &ui->media_list->items[ui->selected_index];
  if (item->filepath[0] == '\0' || !file_exists(item->filepath))
    return;

  SDL_Surface *surface = load_surface_from_file(item->filepath);
  if (!surface)
    return;

  if (ui->zoom_level <= 1.0f) {
    // Use screen-fit version when zoom is at or below 1.0
    if (ui->fullscreen_texture) {
      SDL_DestroyTexture(ui->fullscreen_texture);
      ui->fullscreen_texture = NULL;
    }

    float scale_x = (float)window_w / surface->w;
    float scale_y = (float)window_h / surface->h;
    float scale = scale_x < scale_y ? scale_x : scale_y;

    int32_t target_w = (int)(surface->w * scale);
    int32_t target_h = (int)(surface->h * scale);
    if (target_w < 1)
      target_w = 1;
    if (target_h < 1)
      target_h = 1;

    SDL_Surface *scaled =
        SDL_CreateSurface(target_w, target_h, SDL_PIXELFORMAT_RGB24);
    if (scaled) {
      SDL_Rect src_rect = {0, 0, surface->w, surface->h};
      SDL_Rect dst_rect = {0, 0, target_w, target_h};
      SDL_BlitSurfaceScaled(surface, &src_rect, scaled, &dst_rect,
                            SDL_SCALEMODE_LINEAR);
      ui->fullscreen_texture =
          SDL_CreateTextureFromSurface(ui->renderer, scaled);
      SDL_DestroySurface(scaled);
    }
    // Keep fullres_texture in memory for faster zoom-in later, just mark as not
    // active
  } else {
    // Use full resolution when zoomed in
    if (!ui->fullres_loaded) {
      if (ui->fullres_texture) {
        SDL_DestroyTexture(ui->fullres_texture);
      }
      ui->fullres_texture = SDL_CreateTextureFromSurface(ui->renderer, surface);
      ui->fullres_loaded = true;
    }
    // If fullres is already loaded, we can reuse it (just scale it more)
  }

  SDL_DestroySurface(surface);
}

/**
 * Exit fullscreen mode.
 * @param ui The UIState pointer.
 */
void ui_exit_fullscreen(UIState *ui) {
  ui->is_fullscreen = false;
  ui->zoom_level = 1.0f;
  ui->pan_x = 0.0f;
  ui->pan_y = 0.0f;
  ui->fullres_loaded = false;

  if (ui->fullscreen_texture) {
    SDL_DestroyTexture(ui->fullscreen_texture);
    ui->fullscreen_texture = NULL;
  }
  if (ui->fullres_texture) {
    SDL_DestroyTexture(ui->fullres_texture);
    ui->fullres_texture = NULL;
  }

  ui_scroll_to_selection(ui);
}

/**
 * Handle vim-style key inputs for navigation and zooming.
 * @param ui The UIState pointer.
 * @param key The SDL_Keycode of the pressed key.
 */
void ui_handle_vim_key(UIState *ui, SDL_Keycode key) {
  if (!ui->media_list || ui->media_list->count == 0)
    return;

  if (ui->is_fullscreen) {
    if (key == SDLK_ESCAPE) {
      ui_exit_fullscreen(ui);
    } else if (key == SDLK_L || key == SDLK_RIGHT) {
      if (ui->selected_index < ui->media_list->count - 1) {
        ui->selected_index++;
        ui->zoom_level = 1.0f;
        ui->pan_x = 0.0f;
        ui->pan_y = 0.0f;
        ui->fullres_loaded = false;
        ui_load_fullscreen_image(ui);
      }
    } else if (key == SDLK_H || key == SDLK_LEFT) {
      if (ui->selected_index > 0) {
        ui->selected_index--;
        ui->zoom_level = 1.0f;
        ui->pan_x = 0.0f;
        ui->pan_y = 0.0f;
        ui->fullres_loaded = false;
        ui_load_fullscreen_image(ui);
      }
    } else if (key == SDLK_J) {
      ui->zoom_level *= 1.5f;
      // If zooming in past 1.0, we need full resolution
      if (ui->zoom_level > 1.0f && !ui->fullres_loaded) {
        ui_load_fullscreen_image(ui);
      }
    } else if (key == SDLK_K) {
      ui->zoom_level /= 1.5f;
      if (ui->zoom_level < 1.0f) {
        ui->zoom_level = 1.0f;
        ui->pan_x = 0.0f;
        ui->pan_y = 0.0f;
        // Reload screen-fit version when zooming back to 1.0
        ui_load_fullscreen_image(ui);
      }
    } else if (key == SDLK_1) {
      ui->show_exif_overlay = !ui->show_exif_overlay;
    }
    return;
  }

  int32_t new_selected = ui->selected_index;
  int32_t cols = ui->grid_columns;

  switch (key) {
  case SDLK_H:
    if (new_selected % cols != 0)
      new_selected--;
    break;
  case SDLK_J:
    new_selected += cols;
    if (new_selected >= ui->media_list->count)
      new_selected = ui->media_list->count - 1;
    break;
  case SDLK_K:
    new_selected -= cols;
    if (new_selected < 0)
      new_selected = 0;
    break;
  case SDLK_L:
    if ((new_selected + 1) % cols != 0)
      new_selected++;
    if (new_selected >= ui->media_list->count)
      new_selected = ui->media_list->count - 1;
    break;
  case SDLK_RETURN:
  case SDLK_KP_ENTER:
    ui_enter_fullscreen(ui);
    break;
  case SDLK_ESCAPE:
    break;
  default:
    return;
  }

  if (new_selected != ui->selected_index) {
    ui->selected_index = new_selected;
    ui_scroll_to_selection(ui);
  }
}

/**
 * Render text at the specified position.
 * @param ui The UIState pointer.
 * @param text The text to render.
 * @param x The x position.
 * @param y The y position.
 * @param font The TTF_Font pointer.
 * @param color The SDL_Color for the text.
 */
static void render_text(UIState *ui, const char *text, int32_t x, int32_t y,
                        TTF_Font *font, SDL_Color color) {
  if (!font || !text || text[0] == '\0')
    return;

  SDL_Surface *surface = TTF_RenderText_Blended(font, text, 0, color);
  if (!surface)
    return;

  SDL_Texture *texture = SDL_CreateTextureFromSurface(ui->renderer, surface);
  if (texture) {
    SDL_FRect dst = {(float)x, (float)y, (float)surface->w, (float)surface->h};
    SDL_RenderTexture(ui->renderer, texture, NULL, &dst);
    SDL_DestroyTexture(texture);
  }
  SDL_DestroySurface(surface);
}

/**
 * Render centered text at the specified y position.
 * @param ui The UIState pointer.
 * @param text The text to render.
 * @param y The y position.
 * @param font The TTF_Font pointer.
 * @param color The SDL_Color for the text.
 */
static void render_text_centered(UIState *ui, const char *text, int32_t y,
                                 TTF_Font *font, SDL_Color color) {
  if (!font || !text || text[0] == '\0')
    return;

  int32_t window_width;
  SDL_GetWindowSize(ui->window, &window_width, NULL);

  int32_t text_width, text_height;
  TTF_GetStringSize(font, text, 0, &text_width, &text_height);

  int32_t x = (window_width - text_width) / 2;
  render_text(ui, text, x, y, font, color);
}

/**
 * Draw the filename bar at the bottom of the screen.
 * @param ui The UIState pointer.
 */
static void draw_filename_bar(UIState *ui) {
  if (!ui->media_list || ui->selected_index < 0 ||
      ui->selected_index >= ui->media_list->count)
    return;

  MediaItem *item = &ui->media_list->items[ui->selected_index];
  const char *filename = strrchr(item->filepath, '/');
  if (filename)
    filename++;
  else
    filename = item->filepath;

  int32_t window_width, window_height;
  SDL_GetWindowSize(ui->window, &window_width, &window_height);

  SDL_FRect bar_rect = {0, (float)(window_height - 40), (float)window_width,
                        40};
  SDL_SetRenderDrawColorFloat(ui->renderer, 0.0f, 0.0f, 0.0f, 0.7f);
  SDL_RenderFillRect(ui->renderer, &bar_rect);

  char info_text[PATH_MAX + 32];
  snprintf(info_text, sizeof(info_text), "[%d/%d] %s", ui->selected_index + 1,
           ui->media_list->count, filename);

  SDL_Color fg = {235, 219, 178, 255};
  render_text(ui, info_text, 10, window_height - 30, ui->font, fg);
}

/**
 * Draw the EXIF overlay in fullscreen mode.
 * @param ui The UIState pointer.
 */
static void draw_exif_overlay(UIState *ui) {
  if (!ui->media_list || ui->selected_index < 0 ||
      ui->selected_index >= ui->media_list->count)
    return;

  MediaItem *item = &ui->media_list->items[ui->selected_index];

  int32_t window_width, window_height;
  SDL_GetWindowSize(ui->window, &window_width, &window_height);

  int32_t overlay_width = 300;
  int32_t overlay_height = 150;
  int32_t overlay_x = window_width - overlay_width - 20;
  int32_t overlay_y = 20;

  SDL_FRect overlay_rect = {(float)overlay_x, (float)overlay_y,
                            (float)overlay_width, (float)overlay_height};
  SDL_SetRenderDrawColorFloat(ui->renderer, 0.0f, 0.0f, 0.0f, 0.8f);
  SDL_RenderFillRect(ui->renderer, &overlay_rect);

  SDL_Color fg = {235, 219, 178, 255};
  int32_t y_offset = overlay_y + 10;
  int32_t line_height = 22;

  const char *filename = strrchr(item->filepath, '/');
  if (filename)
    filename++;
  else
    filename = item->filepath;
  render_text(ui, filename, overlay_x + 10, y_offset, ui->font_small, fg);
  y_offset += line_height;

  EXIFData exif_data;
  if (extract_exif_data(item->filepath, &exif_data)) {
    char dim_text[64];
    snprintf(dim_text, sizeof(dim_text), "Dimensions: %dx%d", exif_data.width,
             exif_data.height);
    render_text(ui, dim_text, overlay_x + 10, y_offset, ui->font_small, fg);
    y_offset += line_height;

    if (exif_data.capture_time > 0) {
      time_t capture_time = (time_t)exif_data.capture_time;
      struct tm *tm_info = localtime(&capture_time);
      char time_text[64];
      strftime(time_text, sizeof(time_text), "Captured: %Y-%m-%d %H:%M",
               tm_info);
      render_text(ui, time_text, overlay_x + 10, y_offset, ui->font_small, fg);
      y_offset += line_height;
    }
  } else {
    float tex_width, tex_height;
    if (ui->fullscreen_texture) {
      SDL_GetTextureSize(ui->fullscreen_texture, &tex_width, &tex_height);
      char dim_text[64];
      snprintf(dim_text, sizeof(dim_text), "Dimensions: %.0fx%.0f", tex_width,
               tex_height);
      render_text(ui, dim_text, overlay_x + 10, y_offset, ui->font_small, fg);
      y_offset += line_height;
    }
  }

  const char *ext = strrchr(item->filepath, '.');
  if (ext) {
    char type_text[64];
    snprintf(type_text, sizeof(type_text), "Format: %s", ext + 1);
    render_text(ui, type_text, overlay_x + 10, y_offset, ui->font_small, fg);
  }
}

/**
 * Draw the fullscreen image with zoom and pan.
 * @param ui The UIState pointer.
 */
static void draw_fullscreen(UIState *ui) {
  int32_t window_width, window_height;
  SDL_GetWindowSize(ui->window, &window_width, &window_height);

  SDL_SetRenderDrawColorFloat(ui->renderer, BACKGROUND_COLOR, 1.0f);
  SDL_RenderClear(ui->renderer);

  SDL_Texture *tex_to_render = NULL;
  if (ui->zoom_level > 1.0f && ui->fullres_texture) {
    tex_to_render = ui->fullres_texture;
  } else if (ui->fullscreen_texture) {
    tex_to_render = ui->fullscreen_texture;
  }

  if (!tex_to_render) {
    draw_filename_bar(ui);
    return;
  }

  float tex_width, tex_height;
  SDL_GetTextureSize(tex_to_render, &tex_width, &tex_height);

  float base_scale_x = (float)window_width / tex_width;
  float base_scale_y = (float)window_height / tex_height;
  float base_scale = base_scale_x < base_scale_y ? base_scale_x : base_scale_y;

  float final_scale = base_scale * ui->zoom_level;

  int32_t scaled_width = (int)(tex_width * final_scale);
  int32_t scaled_height = (int)(tex_height * final_scale);

  float center_x = (float)(window_width - scaled_width) / 2 + ui->pan_x;
  float center_y = (float)(window_height - scaled_height) / 2 + ui->pan_y;

  SDL_FRect dst_rect = {center_x, center_y, (float)scaled_width,
                        (float)scaled_height};

  SDL_RenderTexture(ui->renderer, tex_to_render, NULL, &dst_rect);

  draw_filename_bar(ui);

  if (ui->show_exif_overlay) {
    draw_exif_overlay(ui);
  }
}

/**
 * Draw status text in the center of the screen.
 * @param ui The UIState pointer.
 * @param text The status text to display.
 */
static void draw_status_text(UIState *ui, const char *text) {
  int32_t window_width, window_height;
  SDL_GetWindowSize(ui->window, &window_width, &window_height);

  SDL_Color fg = {235, 219, 178, 255};
  int32_t y = window_height / 2 - 30;

  render_text_centered(ui, text, y, ui->font, fg);
}

/**
 * Draw a progress bar with optional text above it.
 * @param ui The UIState pointer.
 * @param progress The progress percentage (0.0 to 100.0).
 * @param text Optional text to display above the progress bar.
 */
static void draw_progress_bar(UIState *ui, float progress, const char *text) {
  int32_t window_width, window_height;
  SDL_GetWindowSize(ui->window, &window_width, &window_height);

  int32_t bar_width = 400;
  int32_t bar_height = 20;
  int32_t bar_x = (window_width - bar_width) / 2;
  int32_t bar_y = window_height / 2 + 20;

  SDL_FRect bg_rect = {(float)bar_x, (float)bar_y, (float)bar_width,
                       (float)bar_height};
  SDL_SetRenderDrawColorFloat(ui->renderer, 0.3f, 0.3f, 0.3f, 1.0f);
  SDL_RenderFillRect(ui->renderer, &bg_rect);

  float fill_width = (progress / 100.0f) * bar_width;
  SDL_FRect fill_rect = {(float)bar_x, (float)bar_y, fill_width,
                         (float)bar_height};
  SDL_SetRenderDrawColorFloat(ui->renderer, PROGRESS_COLOR, 1.0f);
  SDL_RenderFillRect(ui->renderer, &fill_rect);

  char progress_text[64];
  snprintf(progress_text, sizeof(progress_text), "%.0f%%", progress);
  SDL_Color fg = {235, 219, 178, 255};
  render_text_centered(ui, progress_text, bar_y + bar_height + 10,
                       ui->font_small, fg);

  if (text && text[0] != '\0') {
    render_text_centered(ui, text, bar_y - 30, ui->font_small, fg);
  }
}

/**
 * Render the entire UI.
 * @param ui The UIState pointer.
 */
void ui_render(UIState *ui) {
  int32_t window_width, window_height;
  SDL_GetWindowSize(ui->window, &window_width, &window_height);

  SDL_SetRenderDrawColorFloat(ui->renderer, BACKGROUND_COLOR, 1.0f);
  SDL_RenderClear(ui->renderer);

  if (ui->is_fullscreen) {
    draw_fullscreen(ui);
    SDL_RenderPresent(ui->renderer);
    return;
  }

  if (ui->processor && ui->processor->status != STATUS_IDLE &&
      ui->processor->status != STATUS_COMPLETE) {

    pthread_mutex_lock(&ui->processor->mutex);

    draw_status_text(ui, ui->processor->status_text);

    if (ui->processor->status == STATUS_PROCESSING) {
      draw_progress_bar(ui, ui->processor->progress,
                        ui->processor->status_text);
    }

    pthread_mutex_unlock(&ui->processor->mutex);

    SDL_RenderPresent(ui->renderer);
    return;
  }

  if (!ui->media_list || ui->media_list->count == 0) {
    const char *message =
        ui->processor ? ui->processor->status_text : "No media loaded";

    draw_status_text(ui, message);

    SDL_RenderPresent(ui->renderer);
    return;
  }

  int32_t thumb_size = ui->cell_size - ui->cell_padding;
  int32_t grid_width = ui->cell_size + ui->cell_padding;

  int32_t rows = (ui->media_list->count + ui->grid_columns - 1) / ui->grid_columns;

  int32_t start_row = ui->scroll_offset / grid_width;
  int32_t end_row = start_row + (window_height / grid_width) + 2;

  if (end_row > rows)
    end_row = rows;

  for (int32_t row = start_row; row < end_row; row++) {
    for (int32_t col = 0; col < ui->grid_columns; col++) {
      int32_t index = row * ui->grid_columns + col;
      if (index >= ui->media_list->count)
        break;

      int32_t x = ui->grid_offset_x + col * grid_width + ui->cell_padding;
      int32_t y = row * grid_width + ui->cell_padding - ui->scroll_offset;

      SDL_FRect cell_rect = {(float)x, (float)y, (float)thumb_size,
                             (float)thumb_size};

      SDL_SetRenderDrawColorFloat(ui->renderer, 0.2f, 0.2f, 0.2f, 1.0f);
      SDL_RenderFillRect(ui->renderer, &cell_rect);

      if (index == ui->selected_index) {
        SDL_FRect highlight_rect = {(float)x - 2, (float)y - 2,
                                    (float)thumb_size + 4,
                                    (float)thumb_size + 4};
        SDL_SetRenderDrawColorFloat(ui->renderer, PROGRESS_COLOR, 1.0f);
        SDL_RenderFillRect(ui->renderer, &highlight_rect);
      }

      pthread_mutex_lock(&ui->thumbnail_mutex);
      if (index < ui->texture_count && ui->thumbnail_textures[index]) {
        float tex_w, tex_h;
        SDL_GetTextureSize(ui->thumbnail_textures[index], &tex_w, &tex_h);
        float offset_x = (thumb_size - tex_w) / 2.0f;
        float offset_y = (thumb_size - tex_h) / 2.0f;
        SDL_FRect dst_rect = {(float)x + offset_x, (float)y + offset_y, tex_w,
                              tex_h};
        SDL_RenderTexture(ui->renderer, ui->thumbnail_textures[index], NULL,
                          &dst_rect);
      }
      pthread_mutex_unlock(&ui->thumbnail_mutex);
    }
  }

  SDL_RenderPresent(ui->renderer);
}
