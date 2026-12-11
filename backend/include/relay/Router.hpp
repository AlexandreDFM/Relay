#pragma once

#include "relay/Model.hpp"
#include "relay/Protocol.hpp"
#include "relay/security/RateLimiter.hpp"

#include <boost/json.hpp>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace relay {

class AuthService;
class ChatService;
class SessionRegistry;

/// Services shared by every request handler.
struct Services {
    AuthService& auth;
    ChatService& chat;
    const SessionRegistry& registry;
    RateLimiter& authLimiter; ///< auth.* attempts, by client address
};

/// Per-connection state, only touched on the connection's strand.
struct SessionState {
    std::optional<Id> userId;
    std::string tokenHash; ///< hash of the session token, when logged in
    std::string remoteAddress; ///< client IP address
    TokenBucket requests { 40, 20 }; ///< every request, 20 per second with bursts of 40
};

/// Event pushed to other sessions after a request.
struct Outgoing {
    std::vector<Id> recipients;
    std::string frame;
    bool broadcast = false; ///< to every authenticated session (recipients ignored)
};

struct RouteResult {
    std::string reply;
    std::vector<Outgoing> events;
};

/// A request being handled.
struct Call {
    const Request& request;
    SessionState& session;
    Services& services;
    std::vector<Outgoing>& events;

    const boost::json::object& payload() const { return request.payload; }
    /// The logged-in user (routes that require authentication only).
    Id userId() const
    {
        if (!session.userId)
            throw Error(ErrorCode::Unauthorized, "not logged in");
        return *session.userId;
    }
    void emit(std::vector<Id> recipients, std::string_view event, boost::json::object data);
    void broadcast(std::string_view event, boost::json::object data);
};

/// Maps request types to handlers. Thread-safe once every route is added.
class Router {
public:
    using Handler = std::function<boost::json::object(Call&)>;

    struct Route {
        Handler handler;
        bool requiresAuth = true;
        bool authAttempt = false; ///< counted by the authentication rate limiter
    };

    explicit Router(Services& services);

    void add(std::string type, Route route);
    RouteResult handle(SessionState& session, std::string_view frame);

private:
    Services& _services;
    std::unordered_map<std::string, Route> _routes;
};

/// Registers the auth.* and user.* handlers.
void addAuthRoutes(Router& router);
/// Registers the server.*, invite.*, channel.*, dm.* and message.* handlers.
void addChatRoutes(Router& router);

/// Router with every route of the protocol.
Router makeRouter(Services& services);

} // namespace relay
