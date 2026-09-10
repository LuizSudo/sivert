// demo.sv -- SQLite driver demo (driver library is sqlite.sv).
//
// Forward-compatible import: `import` is parsed today but not yet resolved by
// the compiler (single translation unit compilation). Until multi-file imports
// land, build by concatenating the driver and this file:
//
//     cat sqlite.sv demo.sv > program.sv
//     sivert program.sv -l sivert_sqlite_shim -l sqlite3 -o program
//     ./program
//
// (Windows PowerShell: `Get-Content sqlite.sv, demo.sv | Set-Content program.sv`)

import { db_open, db_close, db_execute, db_errmsg, db_prepare,
         stmt_next_row, stmt_finish, stmt_column_int, stmt_column_text,
         DB, Stmt } from "sqlite"

function main() -> int {
    var db: DB
    if !db_open("demo.db", &mut db) {
        println("Failed to open demo.db")
        return 1
    }

    let ok = db_execute(&db,
        "CREATE TABLE IF NOT EXISTS products(" +
        "id INTEGER PRIMARY KEY AUTOINCREMENT, " +
        "name TEXT NOT NULL, price INTEGER NOT NULL)")

    if !ok {
        println("CREATE failed:")
        println(db_errmsg(&db))
        db_close(&mut db)
        return 1
    }

    if !db_execute(&db,
        "INSERT INTO products(name, price) VALUES('Apple', 120)") {
        println("INSERT failed:")
        println(db_errmsg(&db))
        db_close(&mut db)
        return 1
    }

    var stmt: Stmt
    if !db_prepare(&db, "SELECT id, name, price FROM products", &mut stmt) {
        println("SELECT failed:")
        println(db_errmsg(&db))
        db_close(&mut db)
        return 1
    }

    let mut rowCount = 0
    while stmt_next_row(&mut stmt) {
        println(stmt_column_text(&stmt, 1))
        println(stmt_column_int(&stmt, 2).to_string())
        rowCount = rowCount + 1
    }

    stmt_finish(&mut stmt)
    db_close(&mut db)

    println("rows:")
    println(rowCount.to_string())
    return 0
}