#include "relay/db/Database.hpp"

#include <format>
#include <limits>
#include <sqlite3.h>
#include <stdexcept>

namespace relay::db {

namespace {
    int checkedSize(std::string_view text)
    {
        if (text.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
            throw std::length_error("value too large for SQLite");
        return static_cast<int>(text.size());
    }
} // namespace

// ---- Statement ----

Statement::Statement(sqlite3* db, std::string_view sql)
    : _db(db)
{
    // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage): the length is passed explicitly.
    check(sqlite3_prepare_v2(_db, sql.data(), checkedSize(sql), &_stmt, nullptr));
}

Statement::~Statement()
{
    sqlite3_finalize(_stmt);
}

Statement::Statement(Statement&& other) noexcept
    : _db(other._db)
    , _stmt(other._stmt)
{
    other._stmt = nullptr;
}

void Statement::check(int code) const
{
    if (code != SQLITE_OK)
        throw std::runtime_error(std::format("SQLite error {}: {}", code, sqlite3_errmsg(_db)));
}

Statement& Statement::bind(int index, std::int64_t value)
{
    check(sqlite3_bind_int64(_stmt, index, value));
    return *this;
}

Statement& Statement::bind(int index, std::string_view value)
{
    // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage): the length is passed explicitly.
    check(sqlite3_bind_text(_stmt, index, value.data(), checkedSize(value), SQLITE_TRANSIENT));
    return *this;
}

Statement& Statement::bind(int index, std::nullptr_t)
{
    check(sqlite3_bind_null(_stmt, index));
    return *this;
}

Statement& Statement::bind(int index, const std::optional<std::int64_t>& value)
{
    return value ? bind(index, *value) : bind(index, nullptr);
}

Statement& Statement::bind(int index, const std::optional<std::string>& value)
{
    return value ? bind(index, std::string_view(*value)) : bind(index, nullptr);
}

bool Statement::step()
{
    int code = sqlite3_step(_stmt);
    if (code == SQLITE_ROW)
        return true;
    if (code == SQLITE_DONE)
        return false;
    if (code == SQLITE_CONSTRAINT)
        throw std::runtime_error(std::format("SQLite constraint failed: {}", sqlite3_errmsg(_db)));
    check(code);
    return false;
}

void Statement::run()
{
    while (step()) { }
}

void Statement::reset()
{
    sqlite3_reset(_stmt);
    sqlite3_clear_bindings(_stmt);
}

std::int64_t Statement::integer(int column) const
{
    return sqlite3_column_int64(_stmt, column);
}

std::string Statement::text(int column) const
{
    const auto* data = sqlite3_column_text(_stmt, column);
    if (data == nullptr)
        return {};
    return { reinterpret_cast<const char*>(data), static_cast<std::size_t>(sqlite3_column_bytes(_stmt, column)) };
}

std::optional<std::int64_t> Statement::optionalInteger(int column) const
{
    if (sqlite3_column_type(_stmt, column) == SQLITE_NULL)
        return std::nullopt;
    return integer(column);
}

std::optional<std::string> Statement::optionalText(int column) const
{
    if (sqlite3_column_type(_stmt, column) == SQLITE_NULL)
        return std::nullopt;
    return text(column);
}

// ---- Database ----

Database::Database(const std::filesystem::path& path)
{
    const std::string name = path.string();
    if (name != ":memory:" && path.has_parent_path())
        std::filesystem::create_directories(path.parent_path());

    int code = sqlite3_open_v2(
        name.c_str(), &_db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_NOMUTEX, nullptr);
    if (code != SQLITE_OK) {
        std::string message = _db != nullptr ? sqlite3_errmsg(_db) : sqlite3_errstr(code);
        sqlite3_close(_db);
        throw std::runtime_error(std::format("cannot open database {}: {}", name, message));
    }

    sqlite3_busy_timeout(_db, 5000);
    exec("PRAGMA foreign_keys = ON");
    if (name != ":memory:")
        exec("PRAGMA journal_mode = WAL");
    exec("PRAGMA synchronous = NORMAL");
}

Database::~Database()
{
    sqlite3_close(_db);
}

void Database::exec(std::string_view sql)
{
    char* error = nullptr;
    const std::string statement(sql);
    if (sqlite3_exec(_db, statement.c_str(), nullptr, nullptr, &error) != SQLITE_OK) {
        std::string message = error != nullptr ? error : "unknown error";
        sqlite3_free(error);
        throw std::runtime_error(std::format("SQLite error: {}", message));
    }
}

Statement Database::prepare(std::string_view sql)
{
    return { _db, sql };
}

std::int64_t Database::lastInsertId() const
{
    return sqlite3_last_insert_rowid(_db);
}

int Database::changes() const
{
    return sqlite3_changes(_db);
}

void Database::rollback() noexcept
{
    sqlite3_exec(_db, "ROLLBACK", nullptr, nullptr, nullptr);
}

} // namespace relay::db
