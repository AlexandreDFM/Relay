#pragma once

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>

struct sqlite3;
struct sqlite3_stmt;

namespace relay::db {

/// Prepared statement. Parameters are 1-based, columns 0-based.
class Statement {
public:
    Statement(sqlite3* db, std::string_view sql);
    ~Statement();
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    Statement(Statement&& other) noexcept;
    Statement& operator=(Statement&&) = delete;

    Statement& bind(int index, std::int64_t value);
    Statement& bind(int index, std::string_view value);
    Statement& bind(int index, std::nullptr_t);
    Statement& bind(int index, const std::optional<std::int64_t>& value);
    Statement& bind(int index, const std::optional<std::string>& value);

    /// Steps once. Returns true when a row is available.
    bool step();
    /// Runs a statement that returns no row.
    void run();
    void reset();

    std::int64_t integer(int column) const;
    std::string text(int column) const;
    std::optional<std::int64_t> optionalInteger(int column) const;
    std::optional<std::string> optionalText(int column) const;

private:
    void check(int code) const;

    sqlite3* _db;
    sqlite3_stmt* _stmt = nullptr;
};

/// One SQLite connection shared by the server. Callers hold lock() for the duration of their work.
class Database {
public:
    /// Opens (or creates) the database. ":memory:" opens a private in-memory database.
    explicit Database(const std::filesystem::path& path);
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;
    Database(Database&&) = delete;
    Database& operator=(Database&&) = delete;

    [[nodiscard]] std::unique_lock<std::mutex> lock() { return std::unique_lock(_mutex); }

    void exec(std::string_view sql);
    Statement prepare(std::string_view sql);
    std::int64_t lastInsertId() const;
    int changes() const;

    /// Runs fn in a transaction (BEGIN IMMEDIATE), rolled back if fn throws. The lock must be held.
    template <typename Fn> auto transaction(Fn&& fn)
    {
        exec("BEGIN IMMEDIATE");
        try {
            if constexpr (std::is_void_v<decltype(fn())>) {
                fn();
                exec("COMMIT");
            } else {
                auto result = fn();
                exec("COMMIT");
                return result;
            }
        } catch (...) {
            rollback();
            throw;
        }
    }

private:
    void rollback() noexcept;

    sqlite3* _db = nullptr;
    std::mutex _mutex;
};

} // namespace relay::db
