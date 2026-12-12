#pragma once

#include "relay/Model.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace relay {

namespace db {
    class Database;
}

struct ServerCreated {
    Server server;
    Channel general;
};

struct InviteAccepted {
    Server server;
    std::vector<Channel> channels;
    bool alreadyMember = false;
};

struct DmOpened {
    Channel channel;
    bool created = false;
};

struct MessagePage {
    std::vector<Message> messages; ///< oldest first
    bool hasMore = false;
};

struct PostedMessage {
    Message message;
    std::vector<Id> recipients; ///< every member of the channel
    /// True when message.send found a message with the same client id: nothing was stored.
    bool duplicate = false;
};

struct DeletedMessage {
    Id channelId = 0;
    Id messageId = 0;
    std::vector<Id> recipients;
};

/// A member who left, was removed, or got a new role.
struct MemberChange {
    Id serverId = 0;
    Id userId = 0;
    Role role = Role::Member; ///< the new role (setRole)
    std::vector<Id> recipients; ///< the members before the change, the changed one included
};

struct DeletedServer {
    Id serverId = 0;
    std::vector<Id> formerMembers;
};

/// Servers, channels, invites and messages, with every authorization check. Thread-safe.
///
/// A channel the user cannot read is reported as "not found", so that ids do not reveal anything.
class ChatService {
public:
    explicit ChatService(db::Database& db);

    std::vector<Server> serversOf(Id userId);
    std::vector<Channel> channelsOf(Id userId);

    ServerCreated createServer(Id userId, const std::string& name);
    /// Owner only.
    DeletedServer deleteServer(Id userId, Id serverId);

    /// Any member can invite. expiresInSeconds and maxUses are optional limits.
    Invite createInvite(
        Id userId, Id serverId, std::optional<std::int64_t> expiresInSeconds, std::optional<std::int64_t> maxUses);
    InviteAccepted acceptInvite(Id userId, std::string_view code);

    /// Any member but the owner, who deletes the server instead.
    MemberChange leaveServer(Id userId, Id serverId);
    /// The owner removes anyone else; an admin removes plain members only.
    MemberChange removeMember(Id userId, Id serverId, Id memberId);
    /// Owner only: makes another member an admin or a plain member.
    MemberChange setRole(Id userId, Id serverId, Id memberId, Role role);

    /// Owner or admin.
    Channel createChannel(Id userId, Id serverId, const std::string& name);
    /// Owner or admin; server channels only. Returns the deleted channel (with its former members).
    Channel deleteChannel(Id userId, Id channelId);

    /// Opens the direct-message channel between the user and others (creates it if needed).
    DmOpened openDm(Id userId, std::vector<Id> otherUserIds);

    MessagePage messages(Id userId, Id channelId, std::optional<Id> before, std::size_t limit);
    /// With a client id already used by this user in this channel, returns that message (duplicate).
    PostedMessage sendMessage(
        Id userId, Id channelId, const std::string& content, std::optional<std::string> clientId = std::nullopt);
    /// Author only.
    PostedMessage editMessage(Id userId, Id messageId, const std::string& content);
    /// Author, or server owner/admin.
    DeletedMessage deleteMessage(Id userId, Id messageId);

private:
    // The database lock must be held by the caller of these helpers.
    Server loadServer(Id serverId);
    std::vector<Member> loadMembers(Id serverId);
    std::optional<Role> roleIn(Id serverId, Id userId);
    Channel loadChannel(Id channelId);
    std::vector<Channel> loadServerChannels(Id serverId);
    void fillMembers(Channel& channel);
    /// Loads a channel the user can read. Throws Error(NotFound).
    Channel readableChannel(Id userId, Id channelId);
    Message loadMessage(Id messageId);
    std::string uniqueInviteCode();
    /// Removes a member from a server and its channels.
    void dropMember(Id serverId, Id memberId);

    db::Database& _db;
};

} // namespace relay
