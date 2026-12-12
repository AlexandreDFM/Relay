#include "TestSupport.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace relay;
namespace json = boost::json;

TEST_CASE("parseRequest reads id, type and payload")
{
    auto request = parseRequest(R"({"id":"c-1","type":"message.send","payload":{"channelId":3,"content":"a - b"}})");
    CHECK(request.id == "c-1");
    CHECK(request.type == "message.send");
    CHECK(requireId(request.payload, "channelId") == 3);
    CHECK(requireString(request.payload, "content") == "a - b");
}

TEST_CASE("the payload is optional")
{
    CHECK(parseRequest(R"({"id":"1","type":"user.list"})").payload.empty());
    CHECK(parseRequest(R"({"id":"1","type":"user.list","payload":null})").payload.empty());
}

TEST_CASE("malformed requests are rejected")
{
    for (const char* frame :
        { "", "{", "[]", "42", R"({"type":"x"})", R"({"id":1,"type":"x"})", R"({"id":"","type":"x"})", R"({"id":"1"})",
            R"({"id":"1","type":""})", R"({"id":"1","type":"x","payload":[]})" })
        CHECK(throwsCode([&] { parseRequest(frame); }, ErrorCode::BadRequest));

    std::string tooLong = R"({"id":")" + std::string(limits::maxRequestId + 1, 'a') + R"(","type":"x"})";
    CHECK(throwsCode([&] { parseRequest(tooLong); }, ErrorCode::BadRequest));
    std::string huge = R"({"id":"1","type":"x","payload":{"content":")" + std::string(limits::maxFrame, 'a') + R"("}})";
    CHECK(throwsCode([&] { parseRequest(huge); }, ErrorCode::BadRequest));
}

TEST_CASE("peekRequestId recovers the id of an invalid request")
{
    CHECK(peekRequestId(R"({"id":"c-7","type":42})") == "c-7");
    CHECK_FALSE(peekRequestId("not json").has_value());
    CHECK_FALSE(peekRequestId(R"({"id":12})").has_value());
}

TEST_CASE("replies, errors and events are JSON objects")
{
    auto reply = json::parse(formatReply("c-1", { { "n", 1 } })).as_object();
    CHECK(reply.at("id") == "c-1");
    CHECK(reply.at("ok") == true);
    CHECK(reply.at("data").at("n") == 1);

    auto error = json::parse(formatError("", ErrorCode::Forbidden, "no")).as_object();
    CHECK(error.at("id").is_null());
    CHECK(error.at("ok") == false);
    CHECK(error.at("error").at("code") == "FORBIDDEN");

    auto event = json::parse(formatEvent("message.created", { { "x", 2 } })).as_object();
    CHECK(event.at("event") == "message.created");
    CHECK(event.at("data").at("x") == 2);
}

TEST_CASE("payload accessors check types and ranges")
{
    json::object payload { { "id", 5 }, { "negative", -1 }, { "text", "t" }, { "number", 1.5 },
        { "list", json::array { 1 } } };
    CHECK(requireId(payload, "id") == 5);
    CHECK_FALSE(optionalId(payload, "missing").has_value());
    CHECK(throwsCode([&] { requireId(payload, "negative"); }, ErrorCode::BadRequest));
    CHECK(throwsCode([&] { requireId(payload, "number"); }, ErrorCode::BadRequest));
    CHECK(throwsCode([&] { requireId(payload, "text"); }, ErrorCode::BadRequest));
    CHECK(throwsCode([&] { requireString(payload, "id"); }, ErrorCode::BadRequest));
    CHECK(throwsCode([&] { optionalInteger(payload, "id", 10, 20); }, ErrorCode::BadRequest));
    CHECK(requireArray(payload, "list").size() == 1);
}

TEST_CASE("names, passwords and messages are validated")
{
    CHECK(validateName("  Bob  ", limits::maxUserName, "name") == "Bob");
    CHECK(throwsCode([] { validateName("   ", 32, "name"); }, ErrorCode::BadRequest));
    CHECK(throwsCode([] { validateName("a\nb", 32, "name"); }, ErrorCode::BadRequest));
    CHECK(throwsCode([] { validateName(std::string(33, 'a'), 32, "name"); }, ErrorCode::BadRequest));

    CHECK(throwsCode([] { validatePassword("short"); }, ErrorCode::BadRequest));
    CHECK(validatePassword("long enough") == "long enough");

    CHECK(validateMessage("line one\r\nline - two") == "line one\r\nline - two");
    CHECK(throwsCode([] { validateMessage(" \r\n "); }, ErrorCode::BadRequest));
    CHECK(throwsCode([] { validateMessage(std::string("a\0b", 3)); }, ErrorCode::BadRequest));
    CHECK(throwsCode([] { validateMessage(std::string(limits::maxMessage + 1, 'a')); }, ErrorCode::BadRequest));

    CHECK(validateClientId("m-1_aZ") == "m-1_aZ");
    CHECK(throwsCode([] { validateClientId(""); }, ErrorCode::BadRequest));
    CHECK(throwsCode([] { validateClientId("a b"); }, ErrorCode::BadRequest));
    CHECK(throwsCode([] { validateClientId(std::string(limits::maxClientId + 1, 'a')); }, ErrorCode::BadRequest));
}

TEST_CASE("profile pictures are small base64 data URLs of images")
{
    CHECK(validateAvatar("data:image/jpeg;base64,/9j/4AAQ==") == "data:image/jpeg;base64,/9j/4AAQ==");
    CHECK(validateAvatar("data:image/png;base64,iVBORw0K") == "data:image/png;base64,iVBORw0K");
    CHECK(throwsCode([] { validateAvatar("https://example.com/me.jpg"); }, ErrorCode::BadRequest));
    CHECK(throwsCode([] { validateAvatar("data:image/svg+xml;base64,PHN2Zz4="); }, ErrorCode::BadRequest));
    CHECK(throwsCode([] { validateAvatar("data:image/jpeg;base64,"); }, ErrorCode::BadRequest));
    CHECK(throwsCode([] { validateAvatar("data:image/jpeg;base64,<script>"); }, ErrorCode::BadRequest));
    CHECK(throwsCode([] { validateAvatar("data:image/jpeg;base64," + std::string(limits::maxAvatar, 'A')); },
        ErrorCode::BadRequest));
}
