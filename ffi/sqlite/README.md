# SQLite driver for Sivert (FFI)

This directory contains a reference FFI integration: a SQLite driver library
written in Sivert, backed by a small C bridge that flattens the SQLite C API to
integer handles.

| File          | Purpose                                                    |
|---------------|------------------------------------------------------------|
| `sqlite.sv`   | Sivert driver library: `extern function` declarations + wrappers |
| `sqlite_shim.c` | C bridge: `sqlite3*`/`sqlite3_stmt*` as `long` handles, no callbacks |
| `demo.sv`     | Application demo (built together with the driver)          |

## Prerequisites

- `sivert` built on Linux (code generation requires LLVM).
- `libsqlite3` (headers + library). On Debian/Ubuntu:
  `sudo apt install libsqlite3-dev`.

## Build

1. Compile the C bridge into a static library:

   ```sh
   gcc -O2 -c sqlite_shim.c -o sqlite_shim.o
   ar rcs libsivert_sqlite_shim.a sqlite_shim.o
   ```

2. The compiler currently compiles a single translation unit (`import` is
   parsed but not yet resolved), so concatenate the driver and the app:

   ```sh
   cat sqlite.sv demo.sv > program.sv
   ```

3. Compile and link:

   ```sh
   sivert program.sv -l sivert_sqlite_shim -l sqlite3 -o program
   ```

4. Run:

   ```sh
   ./program
   ```

## The driver API

```sivert
var db: DB
if !db_open("app.db", &mut db) { ... }     // open (creates if missing)
db_execute(&db, "CREATE TABLE ...")        // DDL / DML without result rows
db_errmsg(&db)                             // last error text (fresh copy)
db_last_insert_rowid(&db)                  // last inserted id
db_changes(&db)                            // rows changed

var stmt: Stmt
if !db_prepare(&db, "SELECT ...", &mut stmt) { ... }
while stmt_next_row(&mut stmt) {
    stmt_column_text(&stmt, 0)             // TEXT column as Sivert string
    stmt_column_int(&stmt, 1)              // INTEGER column as long
    stmt_column_double(&stmt, 2)           // REAL column as double
    stmt_column_type(&stmt, 0)             // storage class
}
stmt_finish(&mut stmt)
db_close(&mut db)
```

## Ownership contract

Handles are `long` (a Copy type), so the compile-time ownership analyzer does
**not** track them. The caller must uphold the C-style discipline:

- `db_open` success → must `db_close`.
- `db_prepare` success → must `stmt_finish`.
- Failing `db_open`/`db_prepare` leave `handle = 0`; closing/finishing a 0
  handle is a safe no-op.

Text values follow SQLite's rules:

- `db_errmsg` and `stmt_column_text` return **fresh copies** owned by the Sivert
  program (plain `malloc`, same representation the runtime uses for strings).
- Statement text is only guaranteed valid until the next `step`; always use the
  copy returned by `stmt_column_text`.

## Type mapping

| Sivert  | C/Linux ABI                              |
|---------|------------------------------------------|
| `int`   | `int` (i32) — used for SQLite rc codes   |
| `long`  | `int64_t` — handles, row ids, counters   |
| `string`| `char*` (null-terminated)                |
| `&long` | `int64_t*` — out parameter               |
| `double`| `double`                                 |
| `bool`  | derived from comparing an rc code        |

Result codes are non-zero on error: `db_execute`/`db_prepare`/`db_close`
return `bool`; use `db_errmsg(&db)` for the message. `stmt_step` returns the
raw code (`SQLITE_ROW` = 100, `SQLITE_DONE` = 101); use `stmt_next_row` when
you only need "row available".