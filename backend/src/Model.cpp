#include "relay/Model.hpp"

#include <chrono>
#include <format>

namespace json = boost::json;

namespace relay {

namespace {
    json::value optional(const std::optional<std::string>& value)
    {
        return value ? json::value(*value) : json::value(nullptr);
    }

    json::value optional(const std::optional<std::int64_t>& value)
    {
        return value ? json::value(*value) : json::value(nullptr);
    }

    std::string isoAt(std::chrono::system_clock::time_point time)
    {
        return std::format("{:%FT%TZ}", std::chrono::floor<std::chrono::seconds>(time));
    }
} // namespace

std::string_view toString(Role role)
{
    switch (role) {
    case Role::Owner:
        return "owner";
    case Role::Admin:
        return "admin";
    case Role::Member:
        return "member";
    }
    return "member";
}

Role parseRole(std::string_view text)
{
    if (text == "owner")
        return Role::Owner;
    if (text == "admin")
        return Role::Admin;
    return Role::Member;
}

std::string_view toString(ChannelKind kind)
{
    switch (kind) {
    case ChannelKind::Text:
        return "text";
    case ChannelKind::Voice:
        return "voice";
    case ChannelKind::Dm:
        return "dm";
    }
    return "text";
}

ChannelKind parseChannelKind(std::string_view text)
{
    if (text == "voice")
        return ChannelKind::Voice;
    if (text == "dm")
        return ChannelKind::Dm;
    return ChannelKind::Text;
}

json::object toJson(const User& user, bool online)
{
    auto optional
        = [](const std::optional<std::string>& text) { return text ? json::value(*text) : json::value(nullptr); };
    return { { "id", user.id }, { "name", user.name }, { "displayName", optional(user.displayName) },
        { "avatar", optional(user.avatar) }, { "statusText", optional(user.statusText) }, { "online", online } };
}

json::object toJson(const Server& server)
{
    json::array members;
    for (const auto& member : server.members)
        members.emplace_back(json::object { { "userId", member.userId }, { "role", toString(member.role) } });
    return { { "id", server.id }, { "name", server.name }, { "ownerId", server.ownerId },
        { "createdAt", server.createdAt }, { "members", std::move(members) } };
}

json::object toJson(const Channel& channel)
{
    json::array members;
    for (Id id : channel.memberIds)
        members.emplace_back(id);
    return { { "id", channel.id }, { "serverId", optional(channel.serverId) }, { "kind", toString(channel.kind) },
        { "name", channel.name }, { "position", channel.position }, { "createdAt", channel.createdAt },
        { "memberIds", std::move(members) } };
}

json::object toJson(const Message& message)
{
    json::object object { { "id", message.id }, { "channelId", message.channelId }, { "authorId", message.authorId },
        { "content", message.content }, { "createdAt", message.createdAt },
        { "editedAt", optional(message.editedAt) } };
    if (message.clientId)
        object["clientId"] = *message.clientId;
    return object;
}

json::object toJson(const Invite& invite)
{
    return { { "code", invite.code }, { "serverId", invite.serverId }, { "createdBy", invite.createdBy },
        { "createdAt", invite.createdAt }, { "expiresAt", optional(invite.expiresAt) },
        { "maxUses", optional(invite.maxUses) }, { "uses", invite.uses } };
}

std::string nowIso8601()
{
    return isoAt(std::chrono::system_clock::now());
}

std::string isoFromNow(std::int64_t seconds)
{
    return isoAt(std::chrono::system_clock::now() + std::chrono::seconds(seconds));
}

} // namespace relay
