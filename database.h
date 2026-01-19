#ifndef DATABASE_H
#define DATABASE_H

#include <SDL3/SDL.h>
#include <limits.h>
#include <sqlite3.h>
#include <stdbool.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

typedef struct {
  int id;
  char filepath[PATH_MAX];
  char filename[256];
  int64_t capture_time;
  char file_type[16];
  char thumbnail_path[PATH_MAX];
  int width;
  int height;
} MediaItem;

typedef struct {
  MediaItem *items;
  int count;
  int capacity;
} MediaList;

sqlite3 *db_open(const char *path);
bool db_init(sqlite3 *db);
void db_close(sqlite3 *db);
bool db_begin_transaction(sqlite3 *db);
bool db_commit_transaction(sqlite3 *db);
bool db_rollback_transaction(sqlite3 *db);

bool db_insert_media(sqlite3 *db, const char *filepath, const char *filename,
                     int64_t capture_time, const char *file_type,
                     const char *thumbnail_path, int width, int height);
bool db_media_exists(sqlite3 *db, const char *filepath);
MediaList *db_load_all_media(sqlite3 *db);
int db_get_media_count(sqlite3 *db);
MediaList *db_load_media_range(sqlite3 *db, int offset, int limit);
void media_list_free(MediaList *list);
bool db_clear_media(sqlite3 *db);

#endif
