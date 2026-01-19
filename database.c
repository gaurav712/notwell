#include "database.h"
#include <stdlib.h>
#include <string.h>

/**
 * Open a SQLite database at the specified path.
 * @param path The file path to the SQLite database.
 * @return A pointer to the opened sqlite3 database, or NULL on failure.
 */
sqlite3 *db_open(const char *path) {
  sqlite3 *db = NULL;
  int rc = sqlite3_open(path, &db);

  if (rc != SQLITE_OK) {
    SDL_Log("Failed to open database: %s", sqlite3_errmsg(db));
    if (db)
      sqlite3_close(db);
    return NULL;
  }

  return db;
}

/**
 * Initialize the database schema.
 * @param db The sqlite3 database pointer.
 * @return true on success, false on failure.
 */
bool db_init(sqlite3 *db) {
  const char *sql =
      "CREATE TABLE IF NOT EXISTS media ("
      "id INTEGER PRIMARY KEY AUTOINCREMENT, "
      "filepath TEXT UNIQUE NOT NULL, "
      "filename TEXT NOT NULL, "
      "capture_time INTEGER, "
      "file_type TEXT, "
      "thumbnail_path TEXT, "
      "width INTEGER, "
      "height INTEGER, "
      "exif_data TEXT);"

      "CREATE INDEX IF NOT EXISTS idx_capture_time ON media(capture_time);";

  char *err_msg = NULL;
  int rc = sqlite3_exec(db, sql, NULL, NULL, &err_msg);

  if (rc != SQLITE_OK) {
    SDL_Log("Failed to initialize database: %s", err_msg);
    sqlite3_free(err_msg);
    return false;
  }

  return true;
}

/**
 * Close the SQLite database.
 * @param db The sqlite3 database pointer.
 */
void db_close(sqlite3 *db) {
  if (db) {
    sqlite3_close(db);
  }
}

/**
 * Begin a transaction.
 * @param db The sqlite3 database pointer.
 * @return true on success, false on failure.
 */
bool db_begin_transaction(sqlite3 *db) {
  char *err_msg = NULL;
  int rc = sqlite3_exec(db, "BEGIN TRANSACTION;", NULL, NULL, &err_msg);

  if (rc != SQLITE_OK) {
    SDL_Log("Failed to begin transaction: %s", err_msg);
    sqlite3_free(err_msg);
    return false;
  }

  return true;
}

/**
 * Commit a transaction.
 * @param db The sqlite3 database pointer.
 * @return true on success, false on failure.
 */
bool db_commit_transaction(sqlite3 *db) {
  char *err_msg = NULL;
  int rc = sqlite3_exec(db, "COMMIT;", NULL, NULL, &err_msg);

  if (rc != SQLITE_OK) {
    SDL_Log("Failed to commit transaction: %s", err_msg);
    sqlite3_free(err_msg);
    return false;
  }

  return true;
}

/**
 * Rollback a transaction.
 * @param db The sqlite3 database pointer.
 * @return true on success, false on failure.
 */
bool db_rollback_transaction(sqlite3 *db) {
  char *err_msg = NULL;
  int rc = sqlite3_exec(db, "ROLLBACK;", NULL, NULL, &err_msg);

  if (rc != SQLITE_OK) {
    SDL_Log("Failed to rollback transaction: %s", err_msg);
    sqlite3_free(err_msg);
    return false;
  }

  return true;
}

/**
 * Insert a media item into the database.
 * @param db The sqlite3 database pointer.
 * @param filepath The file path of the media.
 * @param filename The file name of the media.
 * @param capture_time The capture time as a Unix timestamp.
 * @param file_type The type of the file (e.g., "image/jpeg").
 * @param thumbnail_path The path to the thumbnail image.
 * @param width The width of the media.
 * @param height The height of the media.
 * @return true on success, false on failure.
 */
bool db_insert_media(sqlite3 *db, const char *filepath, const char *filename,
                     int64_t capture_time, const char *file_type,
                     const char *thumbnail_path, int width, int height) {
  const char *sql = "INSERT OR REPLACE INTO media "
                    "(filepath, filename, capture_time, file_type, "
                    "thumbnail_path, width, height) "
                    "VALUES (?, ?, ?, ?, ?, ?, ?);";

  sqlite3_stmt *stmt;
  int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);

  if (rc != SQLITE_OK) {
    SDL_Log("Failed to prepare statement: %s", sqlite3_errmsg(db));
    return false;
  }

  sqlite3_bind_text(stmt, 1, filepath, -1, SQLITE_STATIC);
  sqlite3_bind_text(stmt, 2, filename, -1, SQLITE_STATIC);
  sqlite3_bind_int64(stmt, 3, capture_time);
  sqlite3_bind_text(stmt, 4, file_type, -1, SQLITE_STATIC);
  sqlite3_bind_text(stmt, 5, thumbnail_path, -1, SQLITE_STATIC);
  sqlite3_bind_int(stmt, 6, width);
  sqlite3_bind_int(stmt, 7, height);

  rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);

  if (rc != SQLITE_DONE) {
    SDL_Log("Failed to insert media: %s", sqlite3_errmsg(db));
    return false;
  }

  return true;
}

/**
 * Check if a media item exists in the database by its file path.
 * @param db The sqlite3 database pointer.
 * @param filepath The file path of the media.
 * @return true if the media exists, false otherwise.
 */
bool db_media_exists(sqlite3 *db, const char *filepath) {
  const char *sql = "SELECT COUNT(*) FROM media WHERE filepath = ?;";

  sqlite3_stmt *stmt;
  int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);

  if (rc != SQLITE_OK) {
    return false;
  }

  sqlite3_bind_text(stmt, 1, filepath, -1, SQLITE_STATIC);

  bool exists = false;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    int count = sqlite3_column_int(stmt, 0);
    exists = (count > 0);
  }

  sqlite3_finalize(stmt);
  return exists;
}

/**
 * Load all media items from the database.
 * @param db The sqlite3 database pointer.
 * @return A pointer to MediaList containing all media items, or NULL on failure.
 */
MediaList *db_load_all_media(sqlite3 *db) {
  const char *sql = "SELECT id, filepath, filename, capture_time, file_type, "
                    "thumbnail_path, width, height FROM media "
                    "ORDER BY capture_time DESC;";

  sqlite3_stmt *stmt;
  int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);

  if (rc != SQLITE_OK) {
    SDL_Log("Failed to prepare statement: %s", sqlite3_errmsg(db));
    return NULL;
  }

  MediaList *list = malloc(sizeof(MediaList));
  list->capacity = 100;
  list->items = malloc(sizeof(MediaItem) * list->capacity);
  list->count = 0;

  while (sqlite3_step(stmt) == SQLITE_ROW) {
    if (list->count >= list->capacity) {
      list->capacity *= 2;
      list->items = realloc(list->items, sizeof(MediaItem) * list->capacity);
    }

    MediaItem *item = &list->items[list->count];
    item->id = sqlite3_column_int(stmt, 0);

    const char *filepath = (const char *)sqlite3_column_text(stmt, 1);
    strncpy(item->filepath, filepath, PATH_MAX - 1);
    item->filepath[PATH_MAX - 1] = '\0';

    const char *filename = (const char *)sqlite3_column_text(stmt, 2);
    strncpy(item->filename, filename, 255);
    item->filename[255] = '\0';

    item->capture_time = sqlite3_column_int64(stmt, 3);

    const char *file_type = (const char *)sqlite3_column_text(stmt, 4);
    strncpy(item->file_type, file_type, 15);
    item->file_type[15] = '\0';

    const char *thumb_path = (const char *)sqlite3_column_text(stmt, 5);
    if (thumb_path) {
      strncpy(item->thumbnail_path, thumb_path, PATH_MAX - 1);
      item->thumbnail_path[PATH_MAX - 1] = '\0';
    } else {
      item->thumbnail_path[0] = '\0';
    }

    item->width = sqlite3_column_int(stmt, 6);
    item->height = sqlite3_column_int(stmt, 7);

    list->count++;
  }

  sqlite3_finalize(stmt);
  return list;
}

/**
 * Get the total count of media items in the database.
 * @param db The sqlite3 database pointer.
 * @return The count of media items.
 */
int db_get_media_count(sqlite3 *db) {
  const char *sql = "SELECT COUNT(*) FROM media;";

  sqlite3_stmt *stmt;
  int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);

  if (rc != SQLITE_OK) {
    SDL_Log("Failed to prepare count statement: %s", sqlite3_errmsg(db));
    return 0;
  }

  int count = 0;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    count = sqlite3_column_int(stmt, 0);
  }

  sqlite3_finalize(stmt);
  return count;
}

/**
 * Load a range of media items from the database.
 * @param db The sqlite3 database pointer.
 * @param offset The offset to start loading from.
 * @param limit The maximum number of items to load.
 * @return A pointer to MediaList containing the loaded media items, or NULL on failure.
 */
MediaList *db_load_media_range(sqlite3 *db, int offset, int limit) {
  const char *sql = "SELECT id, filepath, filename, capture_time, file_type, "
                    "thumbnail_path, width, height FROM media "
                    "ORDER BY capture_time DESC LIMIT ? OFFSET ?;";

  sqlite3_stmt *stmt;
  int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);

  if (rc != SQLITE_OK) {
    SDL_Log("Failed to prepare statement: %s", sqlite3_errmsg(db));
    return NULL;
  }

  sqlite3_bind_int(stmt, 1, limit);
  sqlite3_bind_int(stmt, 2, offset);

  MediaList *list = malloc(sizeof(MediaList));
  list->capacity = limit;
  list->items = malloc(sizeof(MediaItem) * list->capacity);
  list->count = 0;

  while (sqlite3_step(stmt) == SQLITE_ROW) {
    if (list->count >= list->capacity) {
      list->capacity *= 2;
      list->items = realloc(list->items, sizeof(MediaItem) * list->capacity);
    }

    MediaItem *item = &list->items[list->count];
    item->id = sqlite3_column_int(stmt, 0);

    const char *filepath = (const char *)sqlite3_column_text(stmt, 1);
    strncpy(item->filepath, filepath, PATH_MAX - 1);
    item->filepath[PATH_MAX - 1] = '\0';

    const char *filename = (const char *)sqlite3_column_text(stmt, 2);
    strncpy(item->filename, filename, 255);
    item->filename[255] = '\0';

    item->capture_time = sqlite3_column_int64(stmt, 3);

    const char *file_type = (const char *)sqlite3_column_text(stmt, 4);
    strncpy(item->file_type, file_type, 15);
    item->file_type[15] = '\0';

    const char *thumb_path = (const char *)sqlite3_column_text(stmt, 5);
    if (thumb_path) {
      strncpy(item->thumbnail_path, thumb_path, PATH_MAX - 1);
      item->thumbnail_path[PATH_MAX - 1] = '\0';
    } else {
      item->thumbnail_path[0] = '\0';
    }

    item->width = sqlite3_column_int(stmt, 6);
    item->height = sqlite3_column_int(stmt, 7);

    list->count++;
  }

  sqlite3_finalize(stmt);
  return list;
}

/**
 * Free a MediaList structure.
 * @param list The MediaList pointer to free.
 */
void media_list_free(MediaList *list) {
  if (list) {
    free(list->items);
    free(list);
  }
}

/**
 * Clear all media items from the database.
 * @param db The sqlite3 database pointer.
 * @return true on success, false on failure.
 */
bool db_clear_media(sqlite3 *db) {
  const char *sql = "DELETE FROM media;";

  char *err_msg = NULL;
  int rc = sqlite3_exec(db, sql, NULL, NULL, &err_msg);

  if (rc != SQLITE_OK) {
    SDL_Log("Failed to clear media: %s", err_msg);
    sqlite3_free(err_msg);
    return false;
  }

  return true;
}
