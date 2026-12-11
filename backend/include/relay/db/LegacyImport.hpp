#pragma once

#include "relay/security/Crypto.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>

namespace relay::db {

class Database;

struct ImportSummary {
    std::size_t users = 0;
    std::size_t servers = 0;
    std::size_t channels = 0;
    std::size_t messages = 0;
    std::size_t skipped = 0; ///< records dropped because they referenced missing data
};

/// Imports a v1 JSON data folder (User.json, Servers.json, Chats.json, Chats/<id>.json) into an empty
/// database. User ids are kept, plain-text passwords are hashed with Argon2id.
ImportSummary importLegacyData(
    Database& db, const std::filesystem::path& folder, const crypto::PasswordParams& params = {});

/// On first start (no user in the database), imports the legacy data folder if it has a User.json,
/// otherwise the seed folder. Returns the summary when something was imported.
std::optional<ImportSummary> importOnFirstStart(Database& db, const std::filesystem::path& legacyFolder,
    const std::filesystem::path& seedFolder, const crypto::PasswordParams& params = {});

} // namespace relay::db
