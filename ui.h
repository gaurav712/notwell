#ifndef UI_H
#define UI_H

#include "database.h"
#include "processor.h"
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  SDL_Window *window;
  SDL_Renderer *renderer;
  MediaList *media_list;
  ProcessorState *processor;

  int32_t scroll_offset;
  int32_t grid_columns;
  int32_t cell_size;
  int32_t cell_padding;
  int32_t grid_offset_x;

  SDL_Texture **thumbnail_textures;
  bool *thumbnail_loaded;
  int32_t texture_count;

  SDL_Texture *loading_texture;
  SDL_Texture *error_texture;

  int32_t selected_index;
  bool is_fullscreen;
  SDL_Texture *fullscreen_texture;
  bool show_exif_overlay;
  bool single_file_mode;

  float zoom_level;
  float pan_x;
  float pan_y;
  SDL_Texture *fullres_texture;
  bool fullres_loaded;

  int32_t total_media_count;
  int32_t loaded_start_index;
  int32_t loaded_end_index;

  TTF_Font *font;
  TTF_Font *font_small;

  pthread_mutex_t thumbnail_mutex;
  bool viewport_dirty;
  int32_t viewport_start_index;
  int32_t viewport_end_index;
} UIState;

UIState *ui_init(SDL_Window *window, SDL_Renderer *renderer);
void ui_free(UIState *ui);
void ui_render(UIState *ui);
void ui_handle_scroll(UIState *ui, int32_t scroll_y);
void ui_set_media_list(UIState *ui, MediaList *list);
void ui_set_processor(UIState *ui, ProcessorState *processor);
void ui_reload_thumbnails(UIState *ui);
void ui_recalculate_grid(UIState *ui);
void ui_update_viewport(UIState *ui);
void ui_scroll_to_selection(UIState *ui);
void ui_enter_fullscreen(UIState *ui);
void ui_exit_fullscreen(UIState *ui);
void ui_load_fullscreen_image(UIState *ui);
void ui_handle_vim_key(UIState *ui, SDL_Keycode key);

#endif
