#pragma once

#include "relay/Protocol.hpp"
#include "relay/db/Database.hpp"
#include "relay/db/Migrations.hpp"
#include "relay/security/Crypto.hpp"

#include <functional>

/// Cheap Argon2 parameters: the tests check behaviour, not cost.
inline const relay::crypto::PasswordParams testPasswordParams { 1, 8, 1 };

/// In-memory database with the current schema.
struct TestDatabase {
    TestDatabase() { relay::db::migrate(db); }

    relay::db::Database db { ":memory:" };
};

/// True when action throws relay::Error with the given code.
inline bool throwsCode(const std::function<void()>& action, relay::ErrorCode code)
{
    try {
        action();
    } catch (const relay::Error& error) {
        return error.code() == code;
    }
    return false;
}
