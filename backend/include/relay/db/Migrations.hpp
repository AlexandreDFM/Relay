#pragma once

#include <string_view>
#include <vector>

namespace relay::db {

class Database;

struct Migration {
    int version;
    std::string_view name;
    std::string_view sql;
};

/// Migrations compiled from backend/migrations/*.sql, sorted by version.
const std::vector<Migration>& migrations();

/// Applies the pending migrations (tracked with PRAGMA user_version). Returns the schema version.
int migrate(Database& db);

} // namespace relay::db
