#pragma once

#include "relay/Model.hpp"
#include "relay/security/Crypto.hpp"

#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace relay {

namespace db {
    class Database;
}

struct LoginResult {
    User user;
    std::string token; ///< returned once to the client, only its hash is stored
    std::string tokenHash;
    std::string expiresAt;
};

struct ResumedSession {
    User user;
    std::string tokenHash;
    std::string expiresAt;
};

/// Accounts and session tokens. Thread-safe.
class AuthService {
public:
    static constexpr std::chrono::seconds defaultSessionTtl = std::chrono::hours(24 * 30);

    explicit AuthService(
        db::Database& db, crypto::PasswordParams params = {}, std::chrono::seconds sessionTtl = defaultSessionTtl);

    /// Creates an account. The name and password must already be validated. Throws Error(Conflict).
    User registerUser(std::string_view name, std::string_view password);

    /// Checks the credentials and opens a session. Throws Error(Unauthorized).
    LoginResult login(std::string_view name, std::string_view password, const std::optional<std::string>& device);

    /// Resumes a session from its token and extends its lifetime. Throws Error(Unauthorized).
    ResumedSession resume(std::string_view token);

    /// Revokes a session.
    void logout(std::string_view tokenHash);

    std::vector<User> users();
    std::optional<User> user(Id id);

private:
    const std::string& dummyHash();

    db::Database& _db;
    crypto::PasswordParams _params;
    std::chrono::seconds _sessionTtl;
    std::string _dummyHash;
};

} // namespace relay
