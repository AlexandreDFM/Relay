#include "relay/Protocol.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>

namespace relay {

namespace {
    constexpr char separator = '\r';

    /// Number of arguments expected by each opcode, indexed by opcode value.
    constexpr std::array<std::size_t, 15> arity = {
        2, // Login: name, password
        0, // Logout
        2, // Register: name, password
        3, // SendMessage: serverId, chatId, content
        0, // ListChats
        0, // ListServers
        4, // EditMessage: serverId, chatId, messageId, content
        3, // ListMessages: serverId, chatId, limit
        1, // CreateServer: name
        2, // CreateChat: serverId, name
        1, // DeleteServer: serverId
        2, // DeleteChat: serverId, chatId
        1, // JoinServer: invite
        2, // JoinChat: serverId, invite
        0, // ListUsers
    };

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
} // namespace

Request parseRequest(std::string_view frame)
{
    if (frame.empty())
        throw Error(Status::BadRequest, "empty request");
    if (frame.size() > limits::maxFrame)
        throw Error(Status::BadRequest, "request too large");

    auto end = frame.find(separator);
    std::string_view opcodeText = frame.substr(0, end);
    // Tolerate a trailing newline on argument-less requests sent by hand (e.g. "5\n").
    while (!opcodeText.empty() && (opcodeText.back() == '\n' || opcodeText.back() == '\r'))
        opcodeText.remove_suffix(1);

    int value = -1;
    auto [ptr, ec] = std::from_chars(opcodeText.data(), opcodeText.data() + opcodeText.size(), value);
    if (opcodeText.empty() || ec != std::errc() || ptr != opcodeText.data() + opcodeText.size() || value < 0
        || static_cast<std::size_t>(value) >= arity.size())
        throw Error(Status::BadRequest, "unknown opcode");

    Request request { static_cast<Opcode>(value), {} };
    const std::size_t expected = arity[static_cast<std::size_t>(value)];
    if (expected == 0)
        return request;

    if (end == std::string_view::npos)
        throw Error(Status::BadRequest, std::format("expected {} argument(s)", expected));

    std::string_view rest = frame.substr(end + 1);
    for (std::size_t i = 0; i + 1 < expected; ++i) {
        auto next = rest.find(separator);
        if (next == std::string_view::npos)
            throw Error(Status::BadRequest, std::format("expected {} argument(s)", expected));
        request.args.emplace_back(rest.substr(0, next));
        rest.remove_prefix(next + 1);
    }
    // The last argument keeps every remaining byte, separators included.
    request.args.emplace_back(rest);
    return request;
}

int parseId(std::string_view text, std::string_view what)
{
    int value = 0;
    auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || text.size() > 10 || ec != std::errc() || ptr != text.data() + text.size() || value < -1)
        throw Error(Status::BadRequest, std::format("invalid {}", what));
    return value;
}

std::size_t parseCount(std::string_view text, std::size_t max, std::string_view what)
{
    std::size_t value = 0;
    auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || ec != std::errc() || ptr != text.data() + text.size() || value == 0)
        throw Error(Status::BadRequest, std::format("invalid {}", what));
    return std::min(value, max);
}

std::string validateName(std::string_view text, std::size_t maxLength, std::string_view what)
{
    text = trim(text);
    if (text.empty())
        throw Error(Status::BadRequest, std::format("{} is required", what));
    if (text.size() > maxLength)
        throw Error(Status::BadRequest, std::format("{} is too long (max {} bytes)", what, maxLength));
    if (std::any_of(text.begin(), text.end(), [](unsigned char c) { return isControl(c); }))
        throw Error(Status::BadRequest, std::format("{} contains invalid characters", what));
    return std::string(text);
}

std::string validatePassword(std::string_view text)
{
    if (text.size() < limits::minPassword || text.size() > limits::maxPassword)
        throw Error(Status::BadRequest,
            std::format("password must be {} to {} characters", limits::minPassword, limits::maxPassword));
    if (std::any_of(text.begin(), text.end(), [](unsigned char c) { return isControl(c); }))
        throw Error(Status::BadRequest, "password contains invalid characters");
    return std::string(text);
}

std::string validateMessage(std::string_view text)
{
    if (trim(text).find_first_not_of("\r\n") == std::string_view::npos)
        throw Error(Status::BadRequest, "message is empty");
    if (text.size() > limits::maxMessage)
        throw Error(Status::BadRequest, std::format("message is too long (max {} bytes)", limits::maxMessage));
    if (text.find('\0') != std::string_view::npos)
        throw Error(Status::BadRequest, "message contains invalid characters");
    return std::string(text);
}

std::string formatReply(Status status, const boost::json::object& body)
{
    return std::format("{} {}", static_cast<int>(status), boost::json::serialize(body));
}

std::string formatError(Status status, std::string_view message)
{
    return formatReply(status, boost::json::object { { "error", message } });
}

std::string formatEvent(const boost::json::object& body)
{
    return formatReply(Status::Event, body);
}

} // namespace relay
