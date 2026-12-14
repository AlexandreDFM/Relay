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

/// An open session of a user, as listed to them.
struct SessionInfo {
    std::string id; ///< public id: the start of the token hash
    std::string tokenHash;
    std::optional<std::string> device;
    std::string createdAt;
    std::string lastSeenAt;
};

/// A change of profile: an absent field stays as it is, an empty one is removed. The values must
/// already be validated.
struct ProfileChange {
    std::optional<std::optional<std::string>> displayName;
    std::optional<std::optional<std::string>> avatar;
    std::optional<std::optional<std::string>> statusText;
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

    /// Checks the current password, sets the new one (already validated) and revokes every other
    /// session of the user. Returns the hashes of the revoked sessions. Throws Error(Unauthorized).
    std::vector<std::string> changePassword(
        Id userId, std::string_view currentTokenHash, std::string_view currentPassword, std::string_view newPassword);

    /// Checks the password, then deletes the account: the name is freed, the sessions, server
    /// memberships and conversations are removed, and the messages stay (their author shows as
    /// deleted). Refused with Error(Conflict) while the user owns a server. Returns the hashes of
    /// the removed sessions.
    std::vector<std::string> deleteAccount(Id userId, std::string_view password);

    /// Unexpired sessions of a user, most recently used first.
    std::vector<SessionInfo> sessions(Id userId);
    /// Revokes one session of a user by its public id. Returns its token hash. Throws Error(NotFound).
    std::string revokeSession(Id userId, std::string_view sessionId);

    /// Changes the profile of a user and returns it. Throws Error(NotFound).
    User updateProfile(Id userId, const ProfileChange& change);

    std::vector<User> users();
    std::optional<User> user(Id id);

private:
    const std::string& dummyHash();
    /// Throws Error(Unauthorized) unless the password is the user's.
    void checkPassword(Id userId, std::string_view password);

    db::Database& _db;
    crypto::PasswordParams _params;
    std::chrono::seconds _sessionTtl;
    std::string _dummyHash;
};

} // namespace relay
