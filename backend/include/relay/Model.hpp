#pragma once

#include <boost/json.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace relay {

using Id = std::int64_t;

struct User {
    Id id = 0;
    std::string name;
    std::string createdAt;
    /// Profile, chosen by the user; absent when not set.
    std::optional<std::string> displayName;
    /// A small picture, as a data URL (see validateAvatar).
    std::optional<std::string> avatar;
    std::optional<std::string> statusText;
};

enum class Role : std::uint8_t { Owner, Admin, Member };

std::string_view toString(Role role);
Role parseRole(std::string_view text);

struct Member {
    Id userId = 0;
    Role role = Role::Member;
};

struct Server {
    Id id = 0;
    std::string name;
    Id ownerId = 0;
    std::string createdAt;
    std::vector<Member> members;
};

enum class ChannelKind : std::uint8_t { Text, Voice, Dm };

std::string_view toString(ChannelKind kind);
ChannelKind parseChannelKind(std::string_view text);

struct Channel {
    Id id = 0;
    std::optional<Id> serverId; ///< empty for direct messages
    ChannelKind kind = ChannelKind::Text;
    std::string name;
    std::int64_t position = 0;
    std::string createdAt;
    /// Users who can read the channel: the server members, or the DM participants.
    std::vector<Id> memberIds;
};

struct Message {
    Id id = 0;
    Id channelId = 0;
    Id authorId = 0;
    std::string content;
    std::string createdAt;
    std::optional<std::string> editedAt;
    /// Id chosen by the sending client (see message.send), if any.
    std::optional<std::string> clientId;
};

struct Invite {
    std::string code;
    Id serverId = 0;
    Id createdBy = 0;
    std::string createdAt;
    std::optional<std::string> expiresAt;
    std::optional<std::int64_t> maxUses;
    std::int64_t uses = 0;
};

boost::json::object toJson(const User& user, bool online);
boost::json::object toJson(const Server& server);
boost::json::object toJson(const Channel& channel);
boost::json::object toJson(const Message& message);
boost::json::object toJson(const Invite& invite);

/// Current UTC time as ISO 8601 ("2026-12-10T14:41:00Z").
std::string nowIso8601();
/// UTC time `seconds` from now, as ISO 8601.
std::string isoFromNow(std::int64_t seconds);

} // namespace relay
