#include "relay/Router.hpp"

#include "relay/Log.hpp"

#include <format>

namespace relay {

void Call::emit(std::vector<Id> recipients, std::string_view event, boost::json::object data)
{
    if (!recipients.empty())
        events.push_back({ std::move(recipients), formatEvent(event, std::move(data)), false });
}

void Call::broadcast(std::string_view event, boost::json::object data)
{
    events.push_back({ {}, formatEvent(event, std::move(data)), true });
}

Router::Router(Services& services)
    : _services(services)
{
}

void Router::add(std::string type, Route route)
{
    _routes.insert_or_assign(std::move(type), std::move(route));
}

RouteResult Router::handle(SessionState& session, std::string_view frame)
{
    RouteResult result;
    std::string id;
    try {
        if (!session.requests.take()) {
            id = peekRequestId(frame).value_or("");
            throw Error(ErrorCode::RateLimited, "too many requests, slow down");
        }

        id = peekRequestId(frame).value_or("");
        Request request = parseRequest(frame);

        auto route = _routes.find(request.type);
        if (route == _routes.end())
            throw Error(ErrorCode::BadRequest, "unknown request type");
        if (route->second.requiresAuth && !session.userId)
            throw Error(ErrorCode::Unauthorized, "not logged in");
        // Signed-in attempts (password change, account deletion) are counted per account, the
        // others (register, login, resume) per client address.
        if (route->second.authAttempt
            && !_services.authLimiter.allow(
                session.userId ? std::format("user:{}", *session.userId) : session.remoteAddress))
            throw Error(ErrorCode::RateLimited, "too many attempts, try again later");

        log::debug("{} user {} -> {}", session.remoteAddress, session.userId.value_or(-1), request.type);
        Call call { request, session, _services, result.events };
        result.reply = formatReply(request.id, route->second.handler(call));
    } catch (const Error& error) {
        result.events.clear();
        result.reply = formatError(id, error.code(), error.what());
    } catch (const std::exception& error) {
        log::error("request failed: {}", error.what());
        result.events.clear();
        result.reply = formatError(id, ErrorCode::Internal, "internal error");
    }
    return result;
}

Router makeRouter(Services& services)
{
    Router router(services);
    addAuthRoutes(router);
    addChatRoutes(router);
    return router;
}

} // namespace relay
