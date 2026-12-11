#include "relay/db/Migrations.hpp"

#include "relay/Log.hpp"
#include "relay/db/Database.hpp"

#include <format>
#include <stdexcept>

namespace relay::db {

int migrate(Database& db)
{
    auto lock = db.lock();
    auto query = db.prepare("PRAGMA user_version");
    query.step();
    int current = static_cast<int>(query.integer(0));

    const auto& list = migrations();
    if (!list.empty() && current > list.back().version)
        throw std::runtime_error(
            std::format("database schema version {} is newer than this server ({})", current, list.back().version));

    for (const auto& migration : list) {
        if (migration.version <= current)
            continue;
        db.transaction([&] {
            db.exec(migration.sql);
            db.exec(std::format("PRAGMA user_version = {}", migration.version));
        });
        current = migration.version;
        log::info("applied database migration {}", migration.name);
    }
    return current;
}

} // namespace relay::db
