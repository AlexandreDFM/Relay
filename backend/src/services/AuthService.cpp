#include "relay/services/AuthService.hpp"

#include "relay/Protocol.hpp"
#include "relay/db/Database.hpp"

namespace relay {

namespace {
    constexpr std::string_view selectUser = "SELECT id, name, created_at FROM users ";

    User readUser(const db::Statement& row, int first = 0)
    {
        return { row.integer(first), row.text(first + 1), row.text(first + 2) };
    }

    Error invalidSession()
    {
        return { ErrorCode::Unauthorized, "session expired or revoked" };
    }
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
    return { _db.lastInsertId(), std::string(name), now };
}

LoginResult AuthService::login(
    std::string_view name, std::string_view password, const std::optional<std::string>& device)
{
    std::optional<User> found;
    std::string hash;
    {
        auto lock = _db.lock();
        auto query = _db.prepare(
            "SELECT id, name, created_at, password_hash FROM users WHERE name = ?1 AND deleted_at IS NULL");
        query.bind(1, name);
        if (query.step()) {
            found = readUser(query);
            hash = query.text(3);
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
    auto query = _db.prepare("SELECT u.id, u.name, u.created_at, s.expires_at FROM sessions s "
                             "JOIN users u ON u.id = s.user_id AND u.deleted_at IS NULL WHERE s.token_hash = ?1");
    query.bind(1, std::string_view(tokenHash));
    if (!query.step())
        throw invalidSession();

    User user = readUser(query);
    if (query.text(3) <= now) {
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

std::vector<User> AuthService::users()
{
    auto lock = _db.lock();
    auto query = _db.prepare(std::string(selectUser) + "WHERE deleted_at IS NULL ORDER BY id");
    std::vector<User> users;
    while (query.step())
        users.push_back(readUser(query));
    return users;
}

std::optional<User> AuthService::user(Id id)
{
    auto lock = _db.lock();
    auto query = _db.prepare(std::string(selectUser) + "WHERE id = ?1 AND deleted_at IS NULL");
    query.bind(1, id);
    if (!query.step())
        return std::nullopt;
    return readUser(query);
}

} // namespace relay
