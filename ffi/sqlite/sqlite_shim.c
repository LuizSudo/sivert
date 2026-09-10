/*
 * sqlite_shim.c -- C bridge between the Sivert FFI (`extern function`) and
 * SQLite.
 *
 * Design goals:
 *   - No opaque pointers cross the boundary: sqlite3* and sqlite3_stmt* are
 *     carried as integer handles (intptr_t truncated-free, stored in `long`).
 *   - No C callbacks cross the boundary: `shim_db_execute` uses
 *     prepare + step + finalize instead of sqlite3_exec's callback.
 *   - Handles follow the ownership contract of the C API: open -> use ->
 *     close, prepare -> step -> finalize.
 *
 * ABI notes (Linux x86-64):
 *   - Sivert `long`  == int64_t
 *   - Sivert `int`   == int (32-bit)  -- used for SQLite result codes
 *   - Sivert `string`== char* (null-terminated)
 *   - Sivert `&long` == int64_t*      -- an out parameter
 *   - Sivert `double`== double
 */

#include <sqlite3.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef int64_t svert_long;

static sqlite3* as_db(svert_long db) { return (sqlite3*)(intptr_t)db; }

static sqlite3_stmt* as_stmt(svert_long stmt) {
  return (sqlite3_stmt*)(intptr_t)stmt;
}

/* ---- connection ---- */

/* Opens `path` (created when missing). On success *out_db owns a handle that
 * must be closed with shim_db_close. On failure *out_db is set to 0. Returns
 * an SQLite result code. */
int shim_db_open(const char* path, svert_long* out_db) {
  sqlite3* db = NULL;
  int rc;
  if (!out_db) return SQLITE_MISUSE;
  *out_db = 0;
  rc = sqlite3_open_v2(path, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
                       NULL);
  if (rc != SQLITE_OK) {
    if (db) sqlite3_close(db);
    *out_db = 0;
    return rc;
  }
  *out_db = (svert_long)(intptr_t)db;
  return rc;
}

/* Closes a connection; handle 0 is a safe no-op. Returns an SQLite result
 * code. */
int shim_db_close(svert_long db) {
  if (!db) return SQLITE_OK;
  return sqlite3_close(as_db(db));
}

/* Runs an SQL statement that produces no result rows (CREATE/INSERT/UPDATE/
 * DELETE/DDL). Result rows, if any, are skipped. Returns an SQLite result
 * code. */
int shim_db_execute(svert_long db, const char* sql) {
  sqlite3* h = as_db(db);
  sqlite3_stmt* stmt = NULL;
  int rc;
  if (!h || !sql) return SQLITE_MISUSE;
  rc = sqlite3_prepare_v2(h, sql, -1, &stmt, NULL);
  if (rc != SQLITE_OK) return rc;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    /* skip any result rows */
  }
  rc = sqlite3_finalize(stmt);
  return rc;
}

/* Last error message for a connection as a handle (owned by the connection;
 * valid until the next error on the same db, or until close). */
int64_t shim_db_errmsg(svert_long db) {
  if (!db) return 0;
  return (svert_long)(intptr_t)sqlite3_errmsg(as_db(db));
}

int64_t shim_db_last_insert_rowid(svert_long db) {
  if (!db) return 0;
  return (svert_long)sqlite3_last_insert_rowid(as_db(db));
}

int64_t shim_db_changes(svert_long db) {
  if (!db) return 0;
  return (svert_long)sqlite3_changes(as_db(db));
}

/* ---- prepared statements ---- */

/* Prepares a statement. On success *out_stmt owns a handle that must be
 * finalized with shim_stmt_finalize. On failure *out_stmt is set to 0.
 * Returns an SQLite result code. */
int shim_db_prepare(svert_long db, const char* sql, svert_long* out_stmt) {
  sqlite3* h = as_db(db);
  sqlite3_stmt* stmt = NULL;
  int rc;
  if (!out_stmt) return SQLITE_MISUSE;
  *out_stmt = 0;
  if (!h || !sql) return SQLITE_MISUSE;
  rc = sqlite3_prepare_v2(h, sql, -1, &stmt, NULL);
  if (rc != SQLITE_OK) {
    if (stmt) sqlite3_finalize(stmt);
    *out_stmt = 0;
    return rc;
  }
  *out_stmt = (svert_long)(intptr_t)stmt;
  return rc;
}

/* Advances a statement. Returns SQLITE_ROW (100), SQLITE_DONE (101) or an
 * error code. */
int shim_stmt_step(svert_long stmt) {
  if (!stmt) return SQLITE_MISUSE;
  return sqlite3_step(as_stmt(stmt));
}

/* Releases a statement; handle 0 is a safe no-op. Returns an SQLite result
 * code. */
int shim_stmt_finalize(svert_long stmt) {
  if (!stmt) return SQLITE_OK;
  return sqlite3_finalize(as_stmt(stmt));
}

/* ---- column access (valid while the statement is positioned on a row) ---- */

int shim_stmt_column_count(svert_long stmt) {
  if (!stmt) return 0;
  return sqlite3_column_count(as_stmt(stmt));
}

int shim_stmt_column_type(svert_long stmt, int64_t column) {
  if (!stmt) return 0;
  return sqlite3_column_type(as_stmt(stmt), (int)column);
}

/* Returns the 64-bit integer value of a column. */
int64_t shim_stmt_column_i64(svert_long stmt, int64_t column) {
  if (!stmt) return 0;
  return (int64_t)sqlite3_column_int64(as_stmt(stmt), (int)column);
}

double shim_stmt_column_double(svert_long stmt, int64_t column) {
  if (!stmt) return 0.0;
  return sqlite3_column_double(as_stmt(stmt), (int)column);
}

/* Number of bytes in the text value of a column. */
int64_t shim_stmt_column_bytes(svert_long stmt, int64_t column) {
  if (!stmt) return 0;
  return (int64_t)sqlite3_column_bytes(as_stmt(stmt), (int)column);
}

/* Text value of a column as a handle (owned by the statement; valid until the
 * next step/reset/finalize). NULL values yield handle 0. */
int64_t shim_stmt_column_text(svert_long stmt, int64_t column) {
  if (!stmt) return 0;
  return (svert_long)(intptr_t)sqlite3_column_text(as_stmt(stmt),
                                                   (int)column);
}

/* ---- helpers ---- */

/* Copies a C string handle into a fresh, null-terminated Sivert string
 * (plain malloc, same representation the runtime uses for strings). NULL or
 * 0 yields an empty string. The copy is owned by the Sivert program. */
char* shim_text_copy(svert_long text) {
  const char* src = (const char*)(intptr_t)text;
  size_t len;
  char* out;
  if (!src) src = "";
  len = strlen(src);
  out = (char*)malloc(len + 1);
  if (!out) {
    /* Keep the API total; an empty literal is safe to return. */
    return (char*)"";
  }
  memcpy(out, src, len + 1);
  return out;
}