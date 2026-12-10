#include "TestData.hpp"
#include "relay/Commands.hpp"
#include "relay/SessionRegistry.hpp"
#include "relay/Store.hpp"

#include <boost/json.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace relay;
namespace json = boost::json;

namespace {
struct Reply {
    int status;
    json::object body;
};

Reply parse(const std::string& frame)
{
    auto space = frame.find(' ');
    REQUIRE(space != std::string::npos);
    return { std::stoi(frame.substr(0, space)), json::parse(frame.substr(space + 1)).as_object() };
}
} // namespace

TEST_CASE("every request gets exactly one JSON reply")
{
    TestData data;
    Store store(data.path);
    SessionRegistry registry;
    Commands commands(store, registry);

    SECTION("anonymous users can only log in or register")
    {
        CHECK(parse(commands.handle(-1, "5").reply).status == 401);
        auto login = commands.handle(-1, "0\rBob\rpass");
        auto reply = parse(login.reply);
        CHECK(reply.status == 200);
        CHECK(reply.body["user"].as_object()["name"].as_string() == "Bob");
        REQUIRE(login.userId.has_value());
        CHECK(*login.userId == 0);
    }

    SECTION("messages with separators survive the round trip")
    {
        auto sent = commands.handle(0, "3\r0\r0\r2024-11-22 - a/b \"quoted\"");
        auto reply = parse(sent.reply);
        REQUIRE(reply.status == 200);
        REQUIRE(sent.events.size() == 1);
        CHECK(sent.events[0].frame.starts_with("600 "));

        auto list = parse(commands.handle(0, "7\r0\r0\r1").reply);
        auto messages = list.body["messages"].as_array();
        REQUIRE(messages.size() == 1);
        CHECK(messages[0].as_object()["content"].as_string() == "2024-11-22 - a/b \"quoted\"");
    }

    SECTION("bad input yields 400 instead of crashing")
    {
        for (const char* frame : { "", "3", "3\r0", "6\r0\r0", "9\r-1", "7\r0\r0\rabc", "11\rx\ry" })
            CHECK(parse(commands.handle(0, frame).reply).status == 400);
    }

    SECTION("users are listed with presence")
    {
        auto list = parse(commands.handle(0, "14").reply);
        CHECK(list.status == 200);
        CHECK(list.body["users"].as_array().size() == 4);
    }
}
