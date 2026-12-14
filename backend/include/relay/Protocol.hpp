#pragma once

#include <boost/json.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

/// Relay wire protocol, version 2 (see docs/protocol.md). Every frame is a JSON object.
///
/// Request:  {"id": "c-1", "type": "message.send", "payload": {...}}
/// Reply:    {"id": "c-1", "ok": true, "data": {...}}
///           {"id": "c-1", "ok": false, "error": {"code": "FORBIDDEN", "message": "..."}}
/// Event:    {"event": "message.created", "data": {...}}
namespace relay {

inline constexpr int protocolVersion = 2;

enum class ErrorCode : std::uint8_t {
    BadRequest,
    Unauthorized,
    Forbidden,
    NotFound,
    Conflict,
    RateLimited,
    Internal,
};

std::string_view toString(ErrorCode code);

/// Error reported to the client.
class Error : public std::runtime_error {
public:
    Error(ErrorCode code, const std::string& message)
        : std::runtime_error(message)
        , _code(code)
    {
    }

    ErrorCode code() const { return _code; }

private:
    ErrorCode _code;
};

struct Request {
    std::string id;
    std::string type;
    boost::json::object payload;
};

/// Limits applied to user input.
namespace limits {
    inline constexpr std::size_t maxRequestId = 64;
    inline constexpr std::size_t maxUserName = 32;
    inline constexpr std::size_t maxEntityName = 64;
    inline constexpr std::size_t minPassword = 8;
    inline constexpr std::size_t maxPassword = 128;
    inline constexpr std::size_t maxMessage = 4000;
    inline constexpr std::size_t defaultPageSize = 50;
    inline constexpr std::size_t maxPageSize = 100;
    inline constexpr std::size_t maxDmMembers = 10;
    inline constexpr std::size_t maxDevice = 128;
    inline constexpr std::size_t maxClientId = 64;
    inline constexpr std::size_t maxStatusText = 128;
    /// A profile picture, as a data URL: about 36 KiB of image. Every user list carries them.
    inline constexpr std::size_t maxAvatar = std::size_t { 48 } * 1024;
    inline constexpr std::size_t maxFrame = std::size_t { 64 } * 1024;
}

/// Reads the request id of a frame, if any, so that even a malformed request gets an answer.
std::optional<std::string> peekRequestId(std::string_view frame);

/// Parses a request frame. Throws Error(BadRequest) when malformed.
Request parseRequest(std::string_view frame);

std::string formatReply(std::string_view id, boost::json::object data);
/// An empty id is sent as null (the request id could not be read).
std::string formatError(std::string_view id, ErrorCode code, std::string_view message);
std::string formatEvent(std::string_view event, boost::json::object data);

// ---- Payload accessors (throw Error(BadRequest) with the field name) ----

std::int64_t requireId(const boost::json::object& payload, std::string_view key);
std::optional<std::int64_t> optionalId(const boost::json::object& payload, std::string_view key);
std::optional<std::int64_t> optionalInteger(
    const boost::json::object& payload, std::string_view key, std::int64_t min, std::int64_t max);
std::string_view requireString(const boost::json::object& payload, std::string_view key);
std::optional<std::string_view> optionalString(const boost::json::object& payload, std::string_view key);
const boost::json::array& requireArray(const boost::json::object& payload, std::string_view key);

// ---- Validation (throw Error(BadRequest)) ----

/// Trims and validates a user, server or channel name.
std::string validateName(std::string_view text, std::size_t maxLength, std::string_view what);
/// Validates a new password.
std::string validatePassword(std::string_view text);
/// Validates message content (any character but NUL, not blank).
std::string validateMessage(std::string_view text);
/// Validates a client message id: 1 to 64 letters, digits, '-' or '_'.
std::string validateClientId(std::string_view text);
/// Validates a profile picture: a base64 data URL of a JPEG, PNG or WebP image, up to maxAvatar bytes.
std::string validateAvatar(std::string_view text);

} // namespace relay
