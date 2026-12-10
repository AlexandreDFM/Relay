#pragma once

#include <boost/json.hpp>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

/// Relay wire protocol, version 1.1 (see docs/protocol.md).
///
/// Request:  "<opcode>\r<arg1>\r<arg2>..."  (the last argument takes the rest of the frame)
/// Reply:    "<status> <json object>"       (exactly one reply per request, in request order)
/// Event:    "600 <json object>"            (pushed by the server at any time)
namespace relay {

enum class Opcode : int {
    Login = 0,
    Logout = 1,
    Register = 2,
    SendMessage = 3,
    ListChats = 4,
    ListServers = 5,
    EditMessage = 6,
    ListMessages = 7,
    CreateServer = 8,
    CreateChat = 9,
    DeleteServer = 10,
    DeleteChat = 11,
    JoinServer = 12,
    JoinChat = 13,
    ListUsers = 14,
};

enum class Status : int {
    Ok = 200,
    BadRequest = 400,
    Unauthorized = 401,
    Forbidden = 403,
    NotFound = 404,
    Conflict = 409,
    Internal = 500,
    Event = 600,
};

/// Error reported to the client with a status code.
class Error : public std::runtime_error {
public:
    Error(Status status, const std::string& message)
        : std::runtime_error(message)
        , _status(status)
    {
    }

    Status status() const { return _status; }

private:
    Status _status;
};

struct Request {
    Opcode opcode;
    std::vector<std::string> args;
};

/// Limits applied to user input.
namespace limits {
    inline constexpr std::size_t maxUserName = 32;
    inline constexpr std::size_t maxEntityName = 64;
    inline constexpr std::size_t minPassword = 4;
    inline constexpr std::size_t maxPassword = 128;
    inline constexpr std::size_t maxMessage = 4000;
    inline constexpr std::size_t maxMessagesPerPage = 200;
    inline constexpr std::size_t maxFrame = 64 * 1024;
}

/// Parses a request frame. Throws Error(BadRequest) when malformed.
Request parseRequest(std::string_view frame);

/// Strictly parses an id ("-1" is allowed for "no server"). Throws Error(BadRequest).
int parseId(std::string_view text, std::string_view what);

/// Parses a positive count bounded by max. Throws Error(BadRequest).
std::size_t parseCount(std::string_view text, std::size_t max, std::string_view what);

/// Trims and validates a display name. Throws Error(BadRequest).
std::string validateName(std::string_view text, std::size_t maxLength, std::string_view what);

/// Validates a password. Throws Error(BadRequest).
std::string validatePassword(std::string_view text);

/// Validates message content (any character but NUL, not blank). Throws Error(BadRequest).
std::string validateMessage(std::string_view text);

std::string formatReply(Status status, const boost::json::object& body);
std::string formatError(Status status, std::string_view message);
std::string formatEvent(const boost::json::object& body);

} // namespace relay
