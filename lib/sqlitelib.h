#ifndef SQLITELIB_H
#define SQLITELIB_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

struct sqlite3;
struct sqlite3_stmt;

// A prepared statement of one SqliteDb; bind indexes start from 1, column indexes — from 0.
// Every failing method prints "[SqliteStatement.<method>()] ERROR: ..." with the SQLite message and the SQL.
class SqliteStatement {
public:
    SqliteStatement() = default;
    SqliteStatement(const SqliteStatement&) = delete;
    SqliteStatement& operator=(const SqliteStatement&) = delete;
    ~SqliteStatement();

    bool bindText(int index, std::string_view value);
    bool bindInt64(int index, std::int64_t value);
    bool bindBlob(int index, const void* data, std::size_t size);
    bool bindNull(int index);

    bool step(bool& row);                    // row = true: a row is ready; false: done
    bool run();                              // steps a statement that returns no rows
    bool reset();                            // also clears the bindings
    void finalize();

    [[nodiscard]] bool         columnIsNull(int index) const;
    [[nodiscard]] std::int64_t columnInt64(int index) const;
    [[nodiscard]] std::string  columnText(int index) const;
    bool                       columnBlob(int index, void* data, std::size_t size) const;  // exactly size bytes

private:
    friend class SqliteDb;

    bool failed(const char* context, const char* details) const;

    sqlite3*      db_ = nullptr;
    sqlite3_stmt* stmt_ = nullptr;
};

// One connection. Every failing method prints "[SqliteDb.<method>()] ERROR: ..." with the SQLite message.
class SqliteDb {
public:
    SqliteDb() = default;
    SqliteDb(const SqliteDb&) = delete;
    SqliteDb& operator=(const SqliteDb&) = delete;
    ~SqliteDb();

    bool open(const std::filesystem::path& path, bool create);
    void close();
    [[nodiscard]] bool isOpen() const { return db_ != nullptr; }
    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

    bool exec(std::string_view sql);         // one or several statements without results
    bool prepare(std::string_view sql, SqliteStatement& statement);
    bool begin();                            // BEGIN IMMEDIATE
    bool commit();
    bool rollback();
    [[nodiscard]] bool         inTransaction() const;
    [[nodiscard]] std::int64_t lastInsertRowid() const;
    [[nodiscard]] std::int64_t changes() const;

private:
    sqlite3*              db_ = nullptr;
    std::filesystem::path path_;
};

#endif // SQLITELIB_H
