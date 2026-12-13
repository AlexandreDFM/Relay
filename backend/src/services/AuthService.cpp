#include "relay/services/AuthService.hpp"

#include "relay/Protocol.hpp"
#include "relay/db/Database.hpp"

#include <format>

namespace relay {

namespace {
    /// The columns read by readUser, in order.
    constexpr std::string_view userColumns = "id, name, created_at, display_name, avatar_url, status_text";
    /// Number of columns read by readUser: the next column of a query comes after them.
    constexpr int userColumnCount = 6;
    const std::string selectUser = std::format("SELECT {} FROM users ", userColumns);

    User readUser(const db::Statement& row)
    {
        return { .id = row.integer(0),
            .name = row.text(1),
            .createdAt = row.text(2),
            .displayName = row.optionalText(3),
            .avatar = row.optionalText(4),
            .statusText = row.optionalText(5) };
    }

    Error invalidSession()
    {
        return { ErrorCode::Unauthorized, "session expired or revoked" };
    }

    /// Public id of a session: enough of its token hash to be unique, and useless to log in.
    constexpr std::size_t sessionIdLength = 16;
} // namespace

AuthService::AuthService(db::Database& db, crypto::PasswordParams params, std::chrono::seconds sessionTtl)
    : _db(db)
    , _params(params)
    , _sessionTtl(sessionTtl)
    // Verified when the user does not exist, so that both cases take the same time.
    , _dummyHash(crypto::hashPassword(crypto::randomAlphanumeric(16), params))
{
}

const std::string& AuthService::dummyHash()
{
    return _dummyHash;
}

User AuthService::registerUser(std::string_view name, std::string_view password)
{
    // Hashing is slow on purpose: do it before taking the database lock.
    const std::string hash = crypto::hashPassword(password, _params);

    auto lock = _db.lock();
    auto existing = _db.prepare("SELECT 1 FROM users WHERE name = ?1");
    existing.bind(1, name);
    if (existing.step())
        throw Error(ErrorCode::Conflict, "user name already taken");

    const std::string now = nowIso8601();
    auto insert = _db.prepare("INSERT INTO users (name, password_hash, created_at) VALUES (?1, ?2, ?3)");
    insert.bind(1, name).bind(2, std::string_view(hash)).bind(3, std::string_view(now));
    insert.run();
    User user;
    user.id = _db.lastInsertId();
    user.name = std::string(name);
    user.createdAt = now;
    return user;
}

LoginResult AuthService::login(
    std::string_view name, std::string_view password, const std::optional<std::string>& device)
{
    std::optional<User> found;
    std::string hash;
    {
        auto lock = _db.lock();
        auto query = _db.prepare(
            std::format("SELECT {}, password_hash FROM users WHERE name = ?1 AND deleted_at IS NULL", userColumns));
        query.bind(1, name);
        if (query.step()) {
            found = readUser(query);
            hash = query.text(userColumnCount);
        }
    }

    const bool valid = crypto::verifyPassword(found ? hash : dummyHash(), password);
    if (!found || !valid)
        throw Error(ErrorCode::Unauthorized, "invalid user name or password");

    LoginResult result { *found, crypto::newSessionToken(), {}, isoFromNow(_sessionTtl.count()) };
    result.tokenHash = crypto::hashToken(result.token);

    auto lock = _db.lock();
    const std::string now = nowIso8601();
    _db.transaction([&] {
        auto cleanup = _db.prepare("DELETE FROM sessions WHERE user_id = ?1 AND expires_at <= ?2");
        cleanup.bind(1, found->id).bind(2, std::string_view(now));
        cleanup.run();

        auto insert = _db.prepare("INSERT INTO sessions (token_hash, user_id, created_at, expires_at, last_seen_at, "
                                  "device) VALUES (?1, ?2, ?3, ?4, ?3, ?5)");
        insert.bind(1, std::string_view(result.tokenHash))
            .bind(2, found->id)
            .bind(3, std::string_view(now))
            .bind(4, std::string_view(result.expiresAt))
            .bind(5, device);
        insert.run();
    });
    return result;
}

ResumedSession AuthService::resume(std::string_view token)
{
    const std::string tokenHash = crypto::hashToken(token);
    const std::string now = nowIso8601();

    auto lock = _db.lock();
    auto query = _db.prepare("SELECT u.id, u.name, u.created_at, u.display_name, u.avatar_url, u.status_text, "
                             "s.expires_at FROM sessions s "
                             "JOIN users u ON u.id = s.user_id AND u.deleted_at IS NULL WHERE s.token_hash = ?1");
    query.bind(1, std::string_view(tokenHash));
    if (!query.step())
        throw invalidSession();

    User user = readUser(query);
    if (query.text(userColumnCount) <= now) {
        auto remove = _db.prepare("DELETE FROM sessions WHERE token_hash = ?1");
        remove.bind(1, std::string_view(tokenHash));
        remove.run();
        throw invalidSession();
    }

    // Sliding expiration: a session used regularly never expires.
    std::string expiresAt = isoFromNow(_sessionTtl.count());
    auto touch = _db.prepare("UPDATE sessions SET last_seen_at = ?2, expires_at = ?3 WHERE token_hash = ?1");
    touch.bind(1, std::string_view(tokenHash)).bind(2, std::string_view(now)).bind(3, std::string_view(expiresAt));
    touch.run();
    return { std::move(user), tokenHash, std::move(expiresAt) };
}

void AuthService::logout(std::string_view tokenHash)
{
    auto lock = _db.lock();
    auto remove = _db.prepare("DELETE FROM sessions WHERE token_hash = ?1");
    remove.bind(1, tokenHash);
    remove.run();
}

void AuthService::checkPassword(Id userId, std::string_view password)
{
    std::string hash;
    {
        auto lock = _db.lock();
        auto query = _db.prepare("SELECT password_hash FROM users WHERE id = ?1 AND deleted_at IS NULL");
        query.bind(1, userId);
        if (query.step())
            hash = query.text(0);
    }
    // Slow on purpose: outside the database lock.
    if (hash.empty() || !crypto::verifyPassword(hash, password))
        throw Error(ErrorCode::Unauthorized, "wrong password");
}

std::vector<std::string> AuthService::changePassword(
    Id userId, std::string_view currentTokenHash, std::string_view currentPassword, std::string_view newPassword)
{
    checkPassword(userId, currentPassword);
    const std::string hash = crypto::hashPassword(newPassword, _params);

    auto lock = _db.lock();
    std::vector<std::string> revoked;
    _db.transaction([&] {
        auto others = _db.prepare("SELECT token_hash FROM sessions WHERE user_id = ?1 AND token_hash != ?2");
        others.bind(1, userId).bind(2, currentTokenHash);
        while (others.step())
            revoked.push_back(others.text(0));

        auto update = _db.prepare("UPDATE users SET password_hash = ?2 WHERE id = ?1");
        update.bind(1, userId).bind(2, std::string_view(hash));
        update.run();
        auto remove = _db.prepare("DELETE FROM sessions WHERE user_id = ?1 AND token_hash != ?2");
        remove.bind(1, userId).bind(2, currentTokenHash);
        remove.run();
    });
    return revoked;
}

std::vector<std::string> AuthService::deleteAccount(Id userId, std::string_view password)
{
    checkPassword(userId, password);

    auto lock = _db.lock();
    auto owned = _db.prepare("SELECT 1 FROM servers WHERE owner_id = ?1");
    owned.bind(1, userId);
    if (owned.step())
        throw Error(ErrorCode::Conflict, "delete your servers before deleting your account");

    std::vector<std::string> revoked;
    const std::string now = nowIso8601();
    _db.transaction([&] {
        auto open = _db.prepare("SELECT token_hash FROM sessions WHERE user_id = ?1");
        open.bind(1, userId);
        while (open.step())
            revoked.push_back(open.text(0));

        // The row stays, so that messages keep their author id; the name is freed.
        auto update = _db.prepare(
            "UPDATE users SET deleted_at = ?2, name = 'deleted-' || id, password_hash = '', display_name = NULL, "
            "avatar_url = NULL, status_text = NULL WHERE id = ?1");
        update.bind(1, userId).bind(2, std::string_view(now));
        update.run();
        for (const char* sql : { "DELETE FROM sessions WHERE user_id = ?1",
                 "DELETE FROM server_members WHERE user_id = ?1", "DELETE FROM channel_members WHERE user_id = ?1" }) {
            auto remove = _db.prepare(sql);
            remove.bind(1, userId);
            remove.run();
        }
    });
    return revoked;
}

std::vector<SessionInfo> AuthService::sessions(Id userId)
{
    auto lock = _db.lock();
    auto query = _db.prepare("SELECT token_hash, device, created_at, last_seen_at FROM sessions "
                             "WHERE user_id = ?1 AND expires_at > ?2 ORDER BY last_seen_at DESC");
    const std::string now = nowIso8601();
    query.bind(1, userId).bind(2, std::string_view(now));
    std::vector<SessionInfo> sessions;
    while (query.step()) {
        std::string tokenHash = query.text(0);
        sessions.push_back(
            { tokenHash.substr(0, sessionIdLength), tokenHash, query.optionalText(1), query.text(2), query.text(3) });
    }
    return sessions;
}

std::string AuthService::revokeSession(Id userId, std::string_view sessionId)
{
    auto lock = _db.lock();
    if (sessionId.size() == sessionIdLength) {
        auto query
            = _db.prepare("SELECT token_hash FROM sessions WHERE user_id = ?1 AND substr(token_hash, 1, ?3) = ?2");
        query.bind(1, userId).bind(2, sessionId).bind(3, static_cast<std::int64_t>(sessionIdLength));
        if (query.step()) {
            std::string tokenHash = query.text(0);
            auto remove = _db.prepare("DELETE FROM sessions WHERE token_hash = ?1");
            remove.bind(1, std::string_view(tokenHash));
            remove.run();
            return tokenHash;
        }
    }
    throw Error(ErrorCode::NotFound, "session not found");
}

User AuthService::updateProfile(Id userId, const ProfileChange& change)
{
    auto lock = _db.lock();
    auto query = _db.prepare(selectUser + "WHERE id = ?1 AND deleted_at IS NULL");
    query.bind(1, userId);
    if (!query.step())
        throw Error(ErrorCode::NotFound, "user not found");
    User user = readUser(query);

    if (change.displayName)
        user.displayName = *change.displayName;
    if (change.avatar)
        user.avatar = *change.avatar;
    if (change.statusText)
        user.statusText = *change.statusText;

    auto update = _db.prepare("UPDATE users SET display_name = ?2, avatar_url = ?3, status_text = ?4 WHERE id = ?1");
    update.bind(1, userId).bind(2, user.displayName).bind(3, user.avatar).bind(4, user.statusText);
    update.run();
    return user;
}

std::vector<User> AuthService::users()
{
    auto lock = _db.lock();
    auto query = _db.prepare(selectUser + "WHERE deleted_at IS NULL ORDER BY id");
    std::vector<User> users;
    while (query.step())
        users.push_back(readUser(query));
    return users;
}

std::optional<User> AuthService::user(Id id)
{
    auto lock = _db.lock();
    auto query = _db.prepare(selectUser + "WHERE id = ?1 AND deleted_at IS NULL");
    query.bind(1, id);
    if (!query.step())
        return std::nullopt;
    return readUser(query);
}

} // namespace relay
