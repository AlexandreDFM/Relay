#include "relay/Protocol.hpp"

#include <algorithm>
#include <format>

namespace json = boost::json;

namespace relay {

namespace {
    constexpr std::size_t maxTypeLength = 64;

    bool isControl(unsigned char c)
    {
        return c < 0x20 || c == 0x7f;
    }

    std::string_view trim(std::string_view text)
    {
        while (!text.empty() && (text.front() == ' ' || text.front() == '\t'))
            text.remove_prefix(1);
        while (!text.empty() && (text.back() == ' ' || text.back() == '\t'))
            text.remove_suffix(1);
        return text;
    }

    std::optional<json::object> parseObject(std::string_view frame)
    {
        if (frame.size() > limits::maxFrame)
            return std::nullopt;
        boost::system::error_code ec;
        json::parse_options options;
        options.max_depth = 16;
        json::value value = json::parse(frame, ec, {}, options);
        if (ec || !value.is_object())
            return std::nullopt;
        return std::move(value.get_object());
    }

    bool validRequestId(const json::value* id)
    {
        return id != nullptr && id->is_string() && !id->get_string().empty()
            && id->get_string().size() <= limits::maxRequestId;
    }

    Error invalidField(std::string_view key, std::string_view expected)
    {
        return { ErrorCode::BadRequest, std::format("'{}' must be {}", key, expected) };
    }

    std::optional<std::int64_t> toInteger(const json::value& value)
    {
        if (value.is_int64())
            return value.get_int64();
        if (value.is_uint64() && value.get_uint64() <= static_cast<std::uint64_t>(INT64_MAX))
            return static_cast<std::int64_t>(value.get_uint64());
        return std::nullopt;
    }
} // namespace

std::string_view toString(ErrorCode code)
{
    switch (code) {
    case ErrorCode::BadRequest:
        return "BAD_REQUEST";
    case ErrorCode::Unauthorized:
        return "UNAUTHORIZED";
    case ErrorCode::Forbidden:
        return "FORBIDDEN";
    case ErrorCode::NotFound:
        return "NOT_FOUND";
    case ErrorCode::Conflict:
        return "CONFLICT";
    case ErrorCode::RateLimited:
        return "RATE_LIMITED";
    case ErrorCode::Internal:
        return "INTERNAL";
    }
    return "INTERNAL";
}

std::optional<std::string> peekRequestId(std::string_view frame)
{
    auto object = parseObject(frame);
    if (!object)
        return std::nullopt;
    const json::value* id = object->if_contains("id");
    if (!validRequestId(id))
        return std::nullopt;
    return std::string(id->get_string());
}

Request parseRequest(std::string_view frame)
{
    if (frame.size() > limits::maxFrame)
        throw Error(ErrorCode::BadRequest, "request too large");
    auto object = parseObject(frame);
    if (!object)
        throw Error(ErrorCode::BadRequest, "request must be a JSON object");

    const json::value* id = object->if_contains("id");
    if (!validRequestId(id))
        throw Error(ErrorCode::BadRequest,
            std::format("'id' must be a non-empty string of at most {} characters", limits::maxRequestId));

    const json::value* type = object->if_contains("type");
    if (type == nullptr || !type->is_string() || type->get_string().empty()
        || type->get_string().size() > maxTypeLength)
        throw Error(ErrorCode::BadRequest, "'type' must be a non-empty string");

    Request request { std::string(id->get_string()), std::string(type->get_string()), {} };
    if (const json::value* payload = object->if_contains("payload"); payload != nullptr && !payload->is_null()) {
        if (!payload->is_object())
            throw Error(ErrorCode::BadRequest, "'payload' must be an object");
        request.payload = payload->get_object();
    }
    return request;
}

std::string formatReply(std::string_view id, json::object data)
{
    return json::serialize(json::object { { "id", id }, { "ok", true }, { "data", std::move(data) } });
}

std::string formatError(std::string_view id, ErrorCode code, std::string_view message)
{
    json::object reply;
    if (id.empty())
        reply["id"] = nullptr;
    else
        reply["id"] = id;
    reply["ok"] = false;
    reply["error"] = json::object { { "code", toString(code) }, { "message", message } };
    return json::serialize(reply);
}

std::string formatEvent(std::string_view event, json::object data)
{
    return json::serialize(json::object { { "event", event }, { "data", std::move(data) } });
}

// ---- Payload accessors ----

std::int64_t requireId(const json::object& payload, std::string_view key)
{
    auto id = optionalId(payload, key);
    if (!id)
        throw invalidField(key, "an id");
    return *id;
}

std::optional<std::int64_t> optionalId(const json::object& payload, std::string_view key)
{
    return optionalInteger(payload, key, 0, INT64_MAX);
}

std::optional<std::int64_t> optionalInteger(
    const json::object& payload, std::string_view key, std::int64_t min, std::int64_t max)
{
    const json::value* value = payload.if_contains(key);
    if (value == nullptr || value->is_null())
        return std::nullopt;
    auto number = toInteger(*value);
    if (!number || *number < min || *number > max)
        throw invalidField(key, std::format("an integer between {} and {}", min, max));
    return number;
}

std::string_view requireString(const json::object& payload, std::string_view key)
{
    auto text = optionalString(payload, key);
    if (!text)
        throw invalidField(key, "a string");
    return *text;
}

std::optional<std::string_view> optionalString(const json::object& payload, std::string_view key)
{
    const json::value* value = payload.if_contains(key);
    if (value == nullptr || value->is_null())
        return std::nullopt;
    if (!value->is_string())
        throw invalidField(key, "a string");
    return std::string_view(value->get_string());
}

const json::array& requireArray(const json::object& payload, std::string_view key)
{
    const json::value* value = payload.if_contains(key);
    if (value == nullptr || !value->is_array())
        throw invalidField(key, "an array");
    return value->get_array();
}

// ---- Validation ----

std::string validateName(std::string_view text, std::size_t maxLength, std::string_view what)
{
    text = trim(text);
    if (text.empty())
        throw Error(ErrorCode::BadRequest, std::format("{} is required", what));
    if (text.size() > maxLength)
        throw Error(ErrorCode::BadRequest, std::format("{} is too long (max {} bytes)", what, maxLength));
    if (std::any_of(text.begin(), text.end(), [](unsigned char c) { return isControl(c); }))
        throw Error(ErrorCode::BadRequest, std::format("{} contains invalid characters", what));
    return std::string(text);
}

std::string validatePassword(std::string_view text)
{
    if (text.size() < limits::minPassword || text.size() > limits::maxPassword)
        throw Error(ErrorCode::BadRequest,
            std::format("password must be {} to {} characters", limits::minPassword, limits::maxPassword));
    if (std::any_of(text.begin(), text.end(), [](unsigned char c) { return isControl(c); }))
        throw Error(ErrorCode::BadRequest, "password contains invalid characters");
    return std::string(text);
}

std::string validateMessage(std::string_view text)
{
    if (text.find_first_not_of(" \t\r\n") == std::string_view::npos)
        throw Error(ErrorCode::BadRequest, "message is empty");
    if (text.size() > limits::maxMessage)
        throw Error(ErrorCode::BadRequest, std::format("message is too long (max {} bytes)", limits::maxMessage));
    if (text.find('\0') != std::string_view::npos)
        throw Error(ErrorCode::BadRequest, "message contains invalid characters");
    return std::string(text);
}

std::string validateClientId(std::string_view text)
{
    const bool valid
        = !text.empty() && text.size() <= limits::maxClientId && std::all_of(text.begin(), text.end(), [](char c) {
              return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
          });
    if (!valid)
        throw Error(ErrorCode::BadRequest,
            std::format("'clientId' must be 1 to {} letters, digits, '-' or '_'", limits::maxClientId));
    return std::string(text);
}

std::string validateAvatar(std::string_view text)
{
    if (text.size() > limits::maxAvatar)
        throw Error(ErrorCode::BadRequest, std::format("picture is too large (max {} bytes)", limits::maxAvatar));
    std::string_view data = text;
    bool known = false;
    for (std::string_view prefix : { "data:image/jpeg;base64,", "data:image/png;base64,", "data:image/webp;base64," })
        if (data.starts_with(prefix)) {
            data.remove_prefix(prefix.size());
            known = true;
            break;
        }
    const bool base64 = !data.empty() && std::all_of(data.begin(), data.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '+' || c == '/'
            || c == '=';
    });
    if (!known || !base64)
        throw Error(ErrorCode::BadRequest, "'avatar' must be a base64 data URL of a JPEG, PNG or WebP image");
    return std::string(text);
}

} // namespace relay
