// sqlite.sv -- SQLite driver for Sivert (FFI / `extern function`).
//
// Thin, honest wrapper over the C bridge in sqlite_shim.c. Handles
// (`DB.handle`, `Stmt.handle`) are opaque integer addresses of the underlying
// `sqlite3*` / `sqlite3_stmt*`.
//
// Lifecycle contract (manual, like C): handles are `long`, a Copy type, so
// the compile-time ownership analyzer does not track them. The caller must
// uphold the discipline:
//
//     var db: DB
//     if !db_open("app.db", &mut db) { ... }
//     ... db_execute / db_prepare + stmt_next_row + column reads ...
//     db_close(&mut db)
//
// Every handle obtained from a successful open/prepare must eventually be
// released (db_close / stmt_finish). Text returned by stmt_column_text is a
// fresh copy owned by the Sivert program; text obtained through db_errmsg is
// also copied, while the underlying message is owned by the connection.
//
// Build (single translation unit -- `import` is parsed but not yet resolved):
//     cat sqlite.sv app.sv > program.sv
//     sivert program.sv -l sivert_sqlite_shim -l sqlite3 -o program

struct DB {
    handle: long
}

struct Stmt {
    handle: long
}

// SQLite result codes (subset of sqlite3.h)
const SQLITE_OK: int = 0
const SQLITE_ROW: int = 100
const SQLITE_DONE: int = 101

// --- FFI declarations (implemented by sqlite_shim.c) ---

extern function shim_db_open(path: string, out_db: &long) -> int
extern function shim_db_close(db: long) -> int
extern function shim_db_execute(db: long, sql: string) -> int
extern function shim_db_errmsg(db: long) -> long
extern function shim_db_last_insert_rowid(db: long) -> long
extern function shim_db_changes(db: long) -> long
extern function shim_db_prepare(db: long, sql: string, out_stmt: &long) -> int
extern function shim_stmt_step(stmt: long) -> int
extern function shim_stmt_finalize(stmt: long) -> int
extern function shim_stmt_column_count(stmt: long) -> int
extern function shim_stmt_column_type(stmt: long, column: int) -> int
extern function shim_stmt_column_i64(stmt: long, column: int) -> long
extern function shim_stmt_column_double(stmt: long, column: int) -> double
extern function shim_stmt_column_text(stmt: long, column: int) -> long
extern function shim_stmt_column_bytes(stmt: long, column: int) -> long
extern function shim_text_copy(text: long) -> string

// --- connection ---

// Opens `path` (created when missing). On success `out_db` owns a connection
// that must be closed with db_close. On failure `out_db.handle` is 0 and
// db_close remains a safe no-op.
function db_open(path: string, out_db: &mut DB) -> bool {
    var handle: long
    let rc = shim_db_open(path, &handle)
    out_db.handle = handle
    return rc == SQLITE_OK
}

// Closes the connection. A handle of 0 (never opened, or already closed) is a
// safe no-op.
function db_close(db: &mut DB) -> bool {
    let rc = shim_db_close(db.handle)
    db.handle = 0
    return rc == SQLITE_OK
}

// Runs an SQL statement that produces no result rows (CREATE, INSERT, UPDATE,
// DELETE, DDL). Result rows, if present, are skipped.
function db_execute(db: &DB, sql: string) -> bool {
    let rc = shim_db_execute(db.handle, sql)
    return rc == SQLITE_OK
}

// Last error message of the connection as a Sivert string (a fresh copy).
// Empty when there is no error or no connection.
function db_errmsg(db: &DB) -> string {
    return shim_text_copy(shim_db_errmsg(db.handle))
}

// Row id of the most recent successful INSERT on this connection.
function db_last_insert_rowid(db: &DB) -> long {
    return shim_db_last_insert_rowid(db.handle)
}

// Number of rows modified by the most recent INSERT/UPDATE/DELETE.
function db_changes(db: &DB) -> long {
    return shim_db_changes(db.handle)
}

// --- queries ---

// Prepares an SQL query on `db`. On success `stmt` owns a statement that must
// be released with stmt_finish. On failure `stmt.handle` is 0 and
// stmt_finish remains a safe no-op.
function db_prepare(db: &DB, sql: string, stmt: &mut Stmt) -> bool {
    var handle: long
    let rc = shim_db_prepare(db.handle, sql, &handle)
    stmt.handle = handle
    return rc == SQLITE_OK
}

// Advances the statement and returns true while a result row is available.
function stmt_next_row(stmt: &mut Stmt) -> bool {
    let rc = shim_stmt_step(stmt.handle)
    return rc == SQLITE_ROW
}

// Advances the statement and returns the raw sqlite3_step result code
// (SQLITE_ROW = 100 while a row is available, SQLITE_DONE = 101 at the end).
function stmt_step(stmt: &mut Stmt) -> int {
    return shim_stmt_step(stmt.handle)
}

// Releases a statement. A handle of 0 is a safe no-op.
function stmt_finish(stmt: &mut Stmt) -> bool {
    let rc = shim_stmt_finalize(stmt.handle)
    stmt.handle = 0
    return rc == SQLITE_OK
}

// --- column access (valid while the statement is positioned on a row) ---

function stmt_column_count(stmt: &Stmt) -> int {
    return shim_stmt_column_count(stmt.handle)
}

// Storage class of a column value: SQLITE_INTEGER = 1, SQLITE_FLOAT = 2,
// SQLITE_TEXT = 3, SQLITE_BLOB = 4, SQLITE_NULL = 5.
function stmt_column_type(stmt: &Stmt, column: int) -> int {
    return shim_stmt_column_type(stmt.handle, column)
}

function stmt_column_int(stmt: &Stmt, column: int) -> long {
    return shim_stmt_column_i64(stmt.handle, column)
}

function stmt_column_double(stmt: &Stmt, column: int) -> double {
    return shim_stmt_column_double(stmt.handle, column)
}

function stmt_column_bytes(stmt: &Stmt, column: int) -> long {
    return shim_stmt_column_bytes(stmt.handle, column)
}

// Text value of a column as a fresh Sivert string owned by the program.
// NULL values become an empty string.
function stmt_column_text(stmt: &Stmt, column: int) -> string {
    return shim_text_copy(shim_stmt_column_text(stmt.handle, column))
}