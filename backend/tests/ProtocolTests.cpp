#include "relay/Protocol.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace relay;

TEST_CASE("parseRequest splits opcode and arguments")
{
    auto request = parseRequest("0\rBob\rpass");
    CHECK(request.opcode == Opcode::Login);
    REQUIRE(request.args.size() == 2);
    CHECK(request.args[0] == "Bob");
    CHECK(request.args[1] == "pass");
}

TEST_CASE("the last argument keeps separators and dashes")
{
    auto request = parseRequest("3\r-1\r1\rline one\rline - two / three");
    CHECK(request.opcode == Opcode::SendMessage);
    REQUIRE(request.args.size() == 3);
    CHECK(request.args[2] == "line one\rline - two / three");
}

TEST_CASE("argument-less requests ignore trailing data")
{
    CHECK(parseRequest("5").opcode == Opcode::ListServers);
    CHECK(parseRequest("5\n").opcode == Opcode::ListServers);
    CHECK(parseRequest("4\r\n").opcode == Opcode::ListChats);
}

TEST_CASE("malformed requests are rejected, never crash")
{
    for (const char* frame : { "", "\r", "x", "99", "-1", "1a", "3\r0", "0\rBob", "6\r0\r0\r1" })
        CHECK_THROWS_AS(parseRequest(frame), Error);
}

TEST_CASE("parseId is strict")
{
    CHECK(parseId("0", "id") == 0);
    CHECK(parseId("-1", "id") == -1);
    CHECK(parseId("42", "id") == 42);
    for (const char* text : { "", "1abc", "-2", " 1", "1 ", "99999999999", "1/../x" })
        CHECK_THROWS_AS(parseId(text, "id"), Error);
}

TEST_CASE("parseCount is bounded")
{
    CHECK(parseCount("5", 200, "limit") == 5);
    CHECK(parseCount("5000", 200, "limit") == 200);
    CHECK_THROWS_AS(parseCount("0", 200, "limit"), Error);
    CHECK_THROWS_AS(parseCount("-3", 200, "limit"), Error);
}

TEST_CASE("names are trimmed and validated")
{
    CHECK(validateName("  general ", 64, "name") == "general");
    CHECK(validateName("my-server/2", 64, "name") == "my-server/2");
    CHECK_THROWS_AS(validateName("   ", 64, "name"), Error);
    CHECK_THROWS_AS(validateName(std::string(65, 'a'), 64, "name"), Error);
    CHECK_THROWS_AS(validateName("bad\rname", 64, "name"), Error);
}

TEST_CASE("messages and passwords are validated")
{
    CHECK(validateMessage("Salut - ça va ?") == "Salut - ça va ?");
    CHECK_THROWS_AS(validateMessage("  \r\n "), Error);
    CHECK_THROWS_AS(validateMessage(std::string(limits::maxMessage + 1, 'a')), Error);
    CHECK(validatePassword("pass") == "pass");
    CHECK_THROWS_AS(validatePassword("abc"), Error);
}

TEST_CASE("replies are JSON with a status prefix")
{
    CHECK(formatReply(Status::Ok, { { "a", 1 } }) == R"(200 {"a":1})");
    CHECK(formatError(Status::NotFound, "nope") == R"(404 {"error":"nope"})");
    CHECK(formatEvent({ { "event", "x" } }) == R"(600 {"event":"x"})");
}
