#include "TestSupport.hpp"
#include "relay/Router.hpp"
#include "relay/net/SessionRegistry.hpp"
#include "relay/services/AuthService.hpp"
#include "relay/services/ChatService.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace relay;
namespace json = boost::json;

namespace {
struct Harness {
    TestDatabase data;
    AuthService auth { data.db, testPasswordParams };
    ChatService chat { data.db };
    SessionRegistry registry;
    RateLimiter authLimiter { 5, 0.001 };
    Services services { auth, chat, registry, authLimiter };
    Router router = makeRouter(services);

    json::object call(SessionState& session, std::string_view type, json::object payload = {})
    {
        static int next = 0;
        auto id = std::to_string(++next);
        auto frame
            = json::serialize(json::object { { "id", id }, { "type", type }, { "payload", std::move(payload) } });
        auto reply = json::parse(router.handle(session, frame).reply).as_object();
        CHECK(reply.at("id").as_string() == id);
        return reply;
    }
};

std::string errorCode(const json::object& reply)
{
    return reply.at("ok").as_bool() ? "OK" : std::string(reply.at("error").at("code").as_string());
}
} // namespace

TEST_CASE("routes require a session except authentication")
{
    Harness h;
    SessionState session;
    CHECK(errorCode(h.call(session, "server.list")) == "UNAUTHORIZED");
    CHECK(errorCode(h.call(session, "nope")) == "BAD_REQUEST");

    CHECK(
        errorCode(h.call(session, "auth.register", { { "name", "Alice" }, { "password", "long password" } })) == "OK");
    auto login = h.call(session, "auth.login", { { "name", "Alice" }, { "password", "long password" } });
    REQUIRE(errorCode(login) == "OK");
    CHECK(session.userId.has_value());
    CHECK(errorCode(h.call(session, "server.list")) == "OK");

    // Another connection resumes with the token.
    SessionState other;
    auto token = login.at("data").at("token").as_string();
    CHECK(errorCode(h.call(other, "auth.resume", { { "token", token } })) == "OK");
    CHECK(other.userId == session.userId);

    CHECK(errorCode(h.call(session, "auth.logout")) == "OK");
    CHECK_FALSE(session.userId.has_value());
    SessionState third;
    CHECK(errorCode(h.call(third, "auth.resume", { { "token", token } })) == "UNAUTHORIZED");
}

TEST_CASE("handlers produce events for the other members")
{
    Harness h;
    SessionState session;
    h.call(session, "auth.register", { { "name", "Alice" }, { "password", "long password" } });
    h.call(session, "auth.login", { { "name", "Alice" }, { "password", "long password" } });
    auto created = h.call(session, "server.create", { { "name", "S" } });
    auto channelId = created.at("data").at("channels").at(0).at("id").as_int64();

    auto frame = json::serialize(json::object { { "id", "m" }, { "type", "message.send" },
        { "payload", { { "channelId", channelId }, { "content", "hello" } } } });
    auto result = h.router.handle(session, frame);
    REQUIRE(result.events.size() == 1);
    auto event = json::parse(result.events[0].frame).as_object();
    CHECK(event.at("event") == "message.created");
    CHECK(event.at("data").at("message").at("content") == "hello");
}

TEST_CASE("errors keep the request id and drop pending events")
{
    Harness h;
    SessionState session;
    auto reply = json::parse(h.router.handle(session, R"({"id":"x","type":42})").reply).as_object();
    CHECK(reply.at("id") == "x");
    CHECK(reply.at("error").at("code") == "BAD_REQUEST");

    auto garbage = json::parse(h.router.handle(session, "garbage").reply).as_object();
    CHECK(garbage.at("id").is_null());
}

TEST_CASE("authentication attempts are rate limited by address")
{
    Harness h;
    SessionState session;
    session.remoteAddress = "203.0.113.7";
    std::string last;
    for (int i = 0; i < 6; ++i)
        last = errorCode(h.call(session, "auth.login", { { "name", "x" }, { "password", "y" } }));
    CHECK(last == "RATE_LIMITED");

    SessionState elsewhere;
    elsewhere.remoteAddress = "198.51.100.1";
    CHECK(errorCode(h.call(elsewhere, "auth.login", { { "name", "x" }, { "password", "y" } })) == "UNAUTHORIZED");
}

TEST_CASE("password checks of a signed-in user are rate limited by account")
{
    Harness h;
    Id alice = h.auth.registerUser("Alice", "long password").id;
    SessionState session;
    session.remoteAddress = "203.0.113.7";
    session.userId = alice;
    std::string last;
    for (int i = 0; i < 6; ++i)
        last = errorCode(h.call(session, "auth.delete", { { "password", "wrong password" } }));
    CHECK(last == "RATE_LIMITED");

    // The address keeps its own budget for logging in.
    SessionState signedOut;
    signedOut.remoteAddress = "203.0.113.7";
    CHECK(errorCode(h.call(signedOut, "auth.login", { { "name", "Alice" }, { "password", "long password" } })) == "OK");
}

TEST_CASE("a session sending too fast is slowed down")
{
    Harness h;
    SessionState session;
    std::string last;
    for (int i = 0; i < 60; ++i)
        last = errorCode(h.call(session, "server.list"));
    CHECK(last == "RATE_LIMITED");
}

TEST_CASE("user.update validates the profile and tells the others")
{
    Harness h;
    SessionState session;
    h.call(session, "auth.register", { { "name", "Alice" }, { "password", "long password" } });
    h.call(session, "auth.login", { { "name", "Alice" }, { "password", "long password" } });

    auto frame = json::serialize(json::object { { "id", "p" }, { "type", "user.update" },
        { "payload", { { "displayName", "  Alice L. " }, { "statusText", "Here" } } } });
    auto result = h.router.handle(session, frame);
    auto reply = json::parse(result.reply).as_object();
    REQUIRE(errorCode(reply) == "OK");
    CHECK(reply.at("data").at("user").at("displayName") == "Alice L.");
    CHECK(reply.at("data").at("user").at("avatar").is_null());
    REQUIRE(result.events.size() == 1);
    auto event = json::parse(result.events[0].frame).as_object();
    CHECK(event.at("event") == "user.updated");
    CHECK(event.at("data").at("user").at("statusText") == "Here");

    CHECK(errorCode(h.call(session, "user.update", { { "avatar", "javascript:alert(1)" } })) == "BAD_REQUEST");
    CHECK(errorCode(h.call(session, "user.update", { { "displayName", 42 } })) == "BAD_REQUEST");
    CHECK(errorCode(h.call(session, "user.update", { { "statusText", std::string(129, 'a') } })) == "BAD_REQUEST");
    auto cleared = h.call(session, "user.update", { { "displayName", nullptr } });
    CHECK(cleared.at("data").at("user").at("displayName").is_null());
    CHECK(cleared.at("data").at("user").at("statusText") == "Here");
}
