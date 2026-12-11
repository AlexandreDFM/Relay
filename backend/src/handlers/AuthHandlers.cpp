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
        call.session.userId.reset();
        call.session.tokenHash.clear();
        return {};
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
    router.add("user.list", { listUsers, true, false });
}

} // namespace relay
