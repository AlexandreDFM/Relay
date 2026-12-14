#include "relay/Log.hpp"
#include "relay/Router.hpp"
#include "relay/net/SessionRegistry.hpp"
#include "relay/services/AuthService.hpp"

namespace json = boost::json;

namespace relay {

namespace {
    std::optional<std::string> readDevice(const json::object& payload)
    {
        auto device = optionalString(payload, "device");
        if (!device || device->empty())
            return std::nullopt;
        return validateName(*device, limits::maxDevice, "device");
    }

    void signIn(Call& call, Id userId, std::string tokenHash)
    {
        call.session.userId = userId;
        call.session.tokenHash = std::move(tokenHash);
    }

    void signOut(Call& call)
    {
        call.session.userId.reset();
        call.session.tokenHash.clear();
    }

    // auth.register {name, password} -> {user}
    json::object registerUser(Call& call)
    {
        if (call.session.userId)
            throw Error(ErrorCode::BadRequest, "already logged in");
        const auto& payload = call.payload();
        std::string name = validateName(requireString(payload, "name"), limits::maxUserName, "user name");
        std::string password = validatePassword(requireString(payload, "password"));

        User user = call.services.auth.registerUser(name, password);
        log::info("user {} registered", user.id);
        call.broadcast("user.created", { { "user", toJson(user, false) } });
        return { { "user", toJson(user, false) } };
    }

    // auth.login {name, password, device?} -> {user, token, expiresAt}
    json::object login(Call& call)
    {
        const auto& payload = call.payload();
        auto result = call.services.auth.login(
            requireString(payload, "name"), requireString(payload, "password"), readDevice(payload));
        signIn(call, result.user.id, std::move(result.tokenHash));
        log::info("user {} logged in from {}", result.user.id, call.session.remoteAddress);
        return { { "user", toJson(result.user, true) }, { "token", result.token }, { "expiresAt", result.expiresAt } };
    }

    // auth.resume {token} -> {user, expiresAt}
    json::object resume(Call& call)
    {
        auto session = call.services.auth.resume(requireString(call.payload(), "token"));
        signIn(call, session.user.id, std::move(session.tokenHash));
        log::debug("user {} resumed a session from {}", session.user.id, call.session.remoteAddress);
        return { { "user", toJson(session.user, true) }, { "expiresAt", session.expiresAt } };
    }

    // auth.logout {} -> {}
    json::object logout(Call& call)
    {
        call.services.auth.logout(call.session.tokenHash);
        signOut(call);
        return {};
    }

    // auth.password {currentPassword, newPassword} -> {}
    json::object changePassword(Call& call)
    {
        const auto& payload = call.payload();
        std::string newPassword = validatePassword(requireString(payload, "newPassword"));
        const Id userId = call.userId();
        auto revoked = call.services.auth.changePassword(
            userId, call.session.tokenHash, requireString(payload, "currentPassword"), newPassword);
        call.services.registry.closeSessions(userId, revoked);
        log::info("user {} changed their password ({} other session(s) revoked)", userId, revoked.size());
        return {};
    }

    // auth.delete {password} -> {}
    json::object deleteAccount(Call& call)
    {
        const Id userId = call.userId();
        auto revoked = call.services.auth.deleteAccount(userId, requireString(call.payload(), "password"));
        // This connection stays open to get the reply; it is only signed out.
        std::erase(revoked, call.session.tokenHash);
        signOut(call);
        call.services.registry.closeSessions(userId, revoked);
        call.broadcast("user.deleted", { { "userId", userId } });
        log::info("user {} deleted their account", userId);
        return {};
    }

    // session.list {} -> {sessions}
    json::object listSessions(Call& call)
    {
        json::array sessions;
        for (const auto& session : call.services.auth.sessions(call.userId()))
            sessions.push_back(json::object { { "id", session.id },
                { "device", session.device ? json::value(*session.device) : json::value(nullptr) },
                { "createdAt", session.createdAt }, { "lastSeenAt", session.lastSeenAt },
                { "current", session.tokenHash == call.session.tokenHash } });
        return { { "sessions", std::move(sessions) } };
    }

    // session.revoke {sessionId} -> {}
    json::object revokeSession(Call& call)
    {
        const Id userId = call.userId();
        std::string tokenHash = call.services.auth.revokeSession(userId, requireString(call.payload(), "sessionId"));
        if (tokenHash == call.session.tokenHash)
            signOut(call);
        else
            call.services.registry.closeSessions(userId, { tokenHash });
        return {};
    }

    /// Reads an optional profile field: absent, it stays; null or empty, it is removed.
    template <typename Validate>
    std::optional<std::optional<std::string>> readProfileField(
        const json::object& payload, std::string_view key, Validate validate)
    {
        if (!payload.contains(key))
            return std::nullopt;
        auto text = optionalString(payload, key);
        if (!text || text->find_first_not_of(" \t\r\n") == std::string_view::npos)
            return std::optional<std::string> {};
        return std::optional<std::string> { validate(*text) };
    }

    // user.update {displayName?, avatar?, statusText?} -> {user}
    json::object updateProfile(Call& call)
    {
        const auto& payload = call.payload();
        ProfileChange change {
            .displayName = readProfileField(payload, "displayName",
                [](std::string_view text) { return validateName(text, limits::maxUserName, "display name"); }),
            .avatar = readProfileField(payload, "avatar", validateAvatar),
            .statusText = readProfileField(payload, "statusText",
                [](std::string_view text) { return validateName(text, limits::maxStatusText, "status"); }),
        };
        User user = call.services.auth.updateProfile(call.userId(), change);
        call.broadcast("user.updated", { { "user", toJson(user, true) } });
        return { { "user", toJson(user, true) } };
    }

    // user.list {} -> {users}
    json::object listUsers(Call& call)
    {
        auto online = call.services.registry.onlineUsers();
        json::array users;
        for (const auto& user : call.services.auth.users())
            users.emplace_back(toJson(user, online.contains(user.id)));
        return { { "users", std::move(users) } };
    }
} // namespace

void addAuthRoutes(Router& router)
{
    router.add("auth.register", { registerUser, false, true });
    router.add("auth.login", { login, false, true });
    router.add("auth.resume", { resume, false, true });
    router.add("auth.logout", { logout, true, false });
    router.add("auth.password", { changePassword, true, true });
    router.add("auth.delete", { deleteAccount, true, true });
    router.add("session.list", { listSessions, true, false });
    router.add("session.revoke", { revokeSession, true, false });
    router.add("user.list", { listUsers, true, false });
    router.add("user.update", { updateProfile, true, false });
}

} // namespace relay
