#include <cstdio>
#include <cstring>

#include <sqlite3.h>

#include "sqlitelib.h"

static constexpr int SQLITE_BUSY_TIMEOUT_MS = 5000;

// ------------------------------------------------------------------ SqliteDb

SqliteDb::~SqliteDb() {
    close();
}

bool SqliteDb::open(const std::filesystem::path& path, bool create) {
    constexpr const char* context = "[SqliteDb.open()]";
    close();
    const int flags = SQLITE_OPEN_READWRITE | (create ? SQLITE_OPEN_CREATE : 0);
    sqlite3* db = nullptr;
    const int result = sqlite3_open_v2(path.c_str(), &db, flags, nullptr);
    if (result != SQLITE_OK) {
        printf("%s ERROR: %s: %s\n", context, path.c_str(), db ? sqlite3_errmsg(db) : sqlite3_errstr(result));
        if (db) { sqlite3_close(db); }
        return false;
    }
    sqlite3_extended_result_codes(db, 1);
    sqlite3_busy_timeout(db, SQLITE_BUSY_TIMEOUT_MS);
    db_ = db;
    path_ = path;
    return true;
}

void SqliteDb::close() {
    if (!db_) { return; }
    sqlite3_close_v2(db_);
    db_ = nullptr;
    path_.clear();
}

bool SqliteDb::exec(std::string_view sql) {
    constexpr const char* context = "[SqliteDb.exec()]";
    if (!db_) {
        printf("%s ERROR: the database is not open\n", context);
        return false;
    }
    const std::string text(sql);
    char* message = nullptr;
    if (sqlite3_exec(db_, text.c_str(), nullptr, nullptr, &message) != SQLITE_OK) {
        printf("%s ERROR: %s: %s; SQL: %.200s\n", context, path_.c_str(), message ? message : sqlite3_errmsg(db_),
            text.c_str());
        sqlite3_free(message);
        return false;
    }
    return true;
}

bool SqliteDb::prepare(std::string_view sql, SqliteStatement& statement) {
    constexpr const char* context = "[SqliteDb.prepare()]";
    statement.finalize();
    if (!db_) {
        printf("%s ERROR: the database is not open\n", context);
        return false;
    }
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql.data(), int(sql.size()), &stmt, nullptr) != SQLITE_OK) {
        printf("%s ERROR: %s: %s; SQL: %.*s\n", context, path_.c_str(), sqlite3_errmsg(db_), int(sql.size()),
            sql.data());
        return false;
    }
    statement.db_ = db_;
    statement.stmt_ = stmt;
    return true;
}

bool SqliteDb::begin() {
    return exec("BEGIN IMMEDIATE");
}

bool SqliteDb::commit() {
    return exec("COMMIT");
}

bool SqliteDb::rollback() {
    if (!inTransaction()) { return true; }
    return exec("ROLLBACK");
}

bool SqliteDb::inTransaction() const {
    return db_ && sqlite3_get_autocommit(db_) == 0;
}

std::int64_t SqliteDb::lastInsertRowid() const {
    return db_ ? sqlite3_last_insert_rowid(db_) : 0;
}

std::int64_t SqliteDb::changes() const {
    return db_ ? sqlite3_changes64(db_) : 0;
}

// ------------------------------------------------------------------ SqliteStatement

SqliteStatement::~SqliteStatement() {
    finalize();
}

bool SqliteStatement::bindText(int index, std::string_view value) {
    if (sqlite3_bind_text(stmt_, index, value.data(), int(value.size()), SQLITE_TRANSIENT) != SQLITE_OK) {
        return failed("[SqliteStatement.bindText()]", std::to_string(index).c_str());
    }
    return true;
}

bool SqliteStatement::bindInt64(int index, std::int64_t value) {
    if (sqlite3_bind_int64(stmt_, index, value) != SQLITE_OK) {
        return failed("[SqliteStatement.bindInt64()]", std::to_string(index).c_str());
    }
    return true;
}

bool SqliteStatement::bindBlob(int index, const void* data, std::size_t size) {
    if (sqlite3_bind_blob64(stmt_, index, data, size, SQLITE_TRANSIENT) != SQLITE_OK) {
        return failed("[SqliteStatement.bindBlob()]", std::to_string(index).c_str());
    }
    return true;
}

bool SqliteStatement::bindNull(int index) {
    if (sqlite3_bind_null(stmt_, index) != SQLITE_OK) {
        return failed("[SqliteStatement.bindNull()]", std::to_string(index).c_str());
    }
    return true;
}

bool SqliteStatement::step(bool& row) {
    const int result = sqlite3_step(stmt_);
    if (result == SQLITE_ROW) {
        row = true;
        return true;
    }
    row = false;
    if (result == SQLITE_DONE) { return true; }
    return failed("[SqliteStatement.step()]", sqlite3_errstr(result));
}

bool SqliteStatement::run() {
    bool row = false;
    if (!step(row)) { return false; }
    if (row) {
        return failed("[SqliteStatement.run()]", "the statement returned a row");
    }
    return true;
}

bool SqliteStatement::reset() {
    sqlite3_clear_bindings(stmt_);
    if (sqlite3_reset(stmt_) != SQLITE_OK) {
        return failed("[SqliteStatement.reset()]", "reset");
    }
    return true;
}

void SqliteStatement::finalize() {
    if (stmt_) { sqlite3_finalize(stmt_); }
    stmt_ = nullptr;
    db_ = nullptr;
}

bool SqliteStatement::columnIsNull(int index) const {
    return sqlite3_column_type(stmt_, index) == SQLITE_NULL;
}

std::int64_t SqliteStatement::columnInt64(int index) const {
    return sqlite3_column_int64(stmt_, index);
}

std::string SqliteStatement::columnText(int index) const {
    const unsigned char* text = sqlite3_column_text(stmt_, index);
    if (!text) { return {}; }
    return std::string(reinterpret_cast<const char*>(text), size_t(sqlite3_column_bytes(stmt_, index)));
}

bool SqliteStatement::columnBlob(int index, void* data, std::size_t size) const {
    constexpr const char* context = "[SqliteStatement.columnBlob()]";
    const void* blob = sqlite3_column_blob(stmt_, index);
    const int bytes = sqlite3_column_bytes(stmt_, index);
    if (!blob || size_t(bytes) != size) {
        printf("%s ERROR: column %d has %d bytes instead of %zu; SQL: %s\n", context, index, bytes, size,
            sqlite3_sql(stmt_));
        return false;
    }
    memcpy(data, blob, size);
    return true;
}

// ------------------------------------------------------------------ helpers

bool SqliteStatement::failed(const char* context, const char* details) const {
    printf("%s ERROR: %s: %s; SQL: %s\n", context, details, db_ ? sqlite3_errmsg(db_) : "no statement",
        stmt_ ? sqlite3_sql(stmt_) : "-");
    return false;
}
