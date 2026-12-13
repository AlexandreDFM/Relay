#include "relay/services/ChatService.hpp"

#include "relay/Protocol.hpp"
#include "relay/db/Database.hpp"
#include "relay/security/Crypto.hpp"

#include <algorithm>
#include <format>
#include <map>

namespace json = boost::json;

namespace relay {

namespace {
    constexpr std::size_t inviteCodeLength = 12;

    constexpr std::string_view channelColumns = "c.id, c.server_id, c.kind, c.name, c.position, c.created_at";
    constexpr std::string_view messageColumns
        = "id, channel_id, author_id, content, created_at, edited_at, client_id";

    Channel readChannel(const db::Statement& row)
    {
        Channel channel;
        channel.id = row.integer(0);
        channel.serverId = row.optionalInteger(1);
        channel.kind = parseChannelKind(row.text(2));
        channel.name = row.text(3);
        channel.position = row.integer(4);
        channel.createdAt = row.text(5);
        return channel;
    }

    Message readMessage(const db::Statement& row)
    {
        return { row.integer(0), row.integer(1), row.integer(2), row.text(3), row.text(4), row.optionalText(5),
            row.optionalText(6) };
    }

    Error channelNotFound()
    {
        return { ErrorCode::NotFound, "channel not found" };
    }

    Error serverNotFound()
    {
        return { ErrorCode::NotFound, "server not found" };
    }

    bool canManage(std::optional<Role> role)
    {
        return role == Role::Owner || role == Role::Admin;
    }

    std::vector<Id> memberIds(const std::vector<Member>& members)
    {
        std::vector<Id> ids;
        ids.reserve(members.size());
        for (const auto& member : members)
            ids.push_back(member.userId);
        return ids;
    }
} // namespace

ChatService::ChatService(db::Database& db)
    : _db(db)
{
}

// ---- Helpers (lock held) ----

std::vector<Member> ChatService::loadMembers(Id serverId)
{
    auto query
        = _db.prepare("SELECT user_id, role FROM server_members WHERE server_id = ?1 ORDER BY joined_at, user_id");
    query.bind(1, serverId);
    std::vector<Member> members;
    while (query.step())
        members.push_back({ query.integer(0), parseRole(query.text(1)) });
    return members;
}

Server ChatService::loadServer(Id serverId)
{
    auto query = _db.prepare("SELECT id, name, owner_id, created_at FROM servers WHERE id = ?1");
    query.bind(1, serverId);
    if (!query.step())
        throw serverNotFound();
    Server server { query.integer(0), query.text(1), query.integer(2), query.text(3), {} };
    server.members = loadMembers(serverId);
    return server;
}

std::optional<Role> ChatService::roleIn(Id serverId, Id userId)
{
    auto query = _db.prepare("SELECT role FROM server_members WHERE server_id = ?1 AND user_id = ?2");
    query.bind(1, serverId).bind(2, userId);
    if (!query.step())
        return std::nullopt;
    return parseRole(query.text(0));
}

void ChatService::fillMembers(Channel& channel)
{
    if (channel.serverId) {
        channel.memberIds = memberIds(loadMembers(*channel.serverId));
        return;
    }
    auto query = _db.prepare("SELECT user_id FROM channel_members WHERE channel_id = ?1 ORDER BY user_id");
    query.bind(1, channel.id);
    channel.memberIds.clear();
    while (query.step())
        channel.memberIds.push_back(query.integer(0));
}

Channel ChatService::loadChannel(Id channelId)
{
    auto query = _db.prepare(std::format("SELECT {} FROM channels c WHERE c.id = ?1", channelColumns));
    query.bind(1, channelId);
    if (!query.step())
        throw channelNotFound();
    Channel channel = readChannel(query);
    fillMembers(channel);
    return channel;
}

std::vector<Channel> ChatService::loadServerChannels(Id serverId)
{
    auto query = _db.prepare(
        std::format("SELECT {} FROM channels c WHERE c.server_id = ?1 ORDER BY c.position, c.id", channelColumns));
    query.bind(1, serverId);
    std::vector<Channel> channels;
    while (query.step())
        channels.push_back(readChannel(query));
    const auto members = memberIds(loadMembers(serverId));
    for (auto& channel : channels)
        channel.memberIds = members;
    return channels;
}

Channel ChatService::readableChannel(Id userId, Id channelId)
{
    Channel channel = loadChannel(channelId);
    if (std::find(channel.memberIds.begin(), channel.memberIds.end(), userId) == channel.memberIds.end())
        throw channelNotFound();
    return channel;
}

Message ChatService::loadMessage(Id messageId)
{
    auto query
        = _db.prepare(std::format("SELECT {} FROM messages WHERE id = ?1 AND deleted_at IS NULL", messageColumns));
    query.bind(1, messageId);
    if (!query.step())
        throw Error(ErrorCode::NotFound, "message not found");
    return readMessage(query);
}

std::string ChatService::uniqueInviteCode()
{
    auto query = _db.prepare("SELECT 1 FROM invites WHERE code = ?1");
    for (;;) {
        std::string code = crypto::randomAlphanumeric(inviteCodeLength);
        query.reset();
        query.bind(1, std::string_view(code));
        if (!query.step())
            return code;
    }
}

// ---- Servers ----

std::vector<Server> ChatService::serversOf(Id userId)
{
    auto lock = _db.lock();
    auto query = _db.prepare("SELECT s.id, s.name, s.owner_id, s.created_at FROM servers s "
                             "JOIN server_members m ON m.server_id = s.id AND m.user_id = ?1 ORDER BY s.id");
    query.bind(1, userId);
    std::vector<Server> servers;
    while (query.step())
        servers.push_back({ query.integer(0), query.text(1), query.integer(2), query.text(3), {} });
    for (auto& server : servers)
        server.members = loadMembers(server.id);
    return servers;
}

std::vector<Channel> ChatService::channelsOf(Id userId)
{
    auto lock = _db.lock();
    auto query = _db.prepare(std::format("SELECT {0} FROM channels c "
                                         "JOIN server_members m ON m.server_id = c.server_id AND m.user_id = ?1 "
                                         "UNION ALL "
                                         "SELECT {0} FROM channels c "
                                         "JOIN channel_members cm ON cm.channel_id = c.id AND cm.user_id = ?1 "
                                         "WHERE c.kind = 'dm' "
                                         "ORDER BY 2, 5, 1",
        channelColumns));
    query.bind(1, userId);
    std::vector<Channel> channels;
    while (query.step())
        channels.push_back(readChannel(query));

    std::map<Id, std::vector<Id>> serverMembers;
    for (auto& channel : channels) {
        if (!channel.serverId) {
            fillMembers(channel);
            continue;
        }
        auto [it, inserted] = serverMembers.try_emplace(*channel.serverId);
        if (inserted)
            it->second = memberIds(loadMembers(*channel.serverId));
        channel.memberIds = it->second;
    }
    return channels;
}

ServerCreated ChatService::createServer(Id userId, const std::string& name)
{
    auto lock = _db.lock();
    return _db.transaction([&] {
        const std::string now = nowIso8601();
        auto server = _db.prepare("INSERT INTO servers (name, owner_id, created_at) VALUES (?1, ?2, ?3)");
        server.bind(1, std::string_view(name)).bind(2, userId).bind(3, std::string_view(now));
        server.run();
        const Id serverId = _db.lastInsertId();

        auto member = _db.prepare(
            "INSERT INTO server_members (server_id, user_id, role, joined_at) VALUES (?1, ?2, 'owner', ?3)");
        member.bind(1, serverId).bind(2, userId).bind(3, std::string_view(now));
        member.run();

        // Every server starts with a "general" channel.
        auto channel = _db.prepare(
            "INSERT INTO channels (server_id, kind, name, position, created_at) VALUES (?1, 'text', 'general', 0, ?2)");
        channel.bind(1, serverId).bind(2, std::string_view(now));
        channel.run();

        return ServerCreated { loadServer(serverId), loadChannel(_db.lastInsertId()) };
    });
}

DeletedServer ChatService::deleteServer(Id userId, Id serverId)
{
    auto lock = _db.lock();
    auto role = roleIn(serverId, userId);
    if (!role)
        throw serverNotFound();
    if (role != Role::Owner)
        throw Error(ErrorCode::Forbidden, "only the server owner can delete it");

    DeletedServer deleted { serverId, memberIds(loadMembers(serverId)) };
    auto remove = _db.prepare("DELETE FROM servers WHERE id = ?1");
    remove.bind(1, serverId);
    remove.run(); // channels, messages, members and invites are removed by cascade
    return deleted;
}

// ---- Members ----

void ChatService::dropMember(Id serverId, Id memberId)
{
    _db.transaction([&] {
        auto remove = _db.prepare("DELETE FROM server_members WHERE server_id = ?1 AND user_id = ?2");
        remove.bind(1, serverId).bind(2, memberId);
        remove.run();
        auto reads = _db.prepare("DELETE FROM channel_members WHERE user_id = ?2 AND channel_id IN (SELECT id FROM "
                                 "channels WHERE server_id = ?1)");
        reads.bind(1, serverId).bind(2, memberId);
        reads.run();
    });
}

MemberChange ChatService::leaveServer(Id userId, Id serverId)
{
    auto lock = _db.lock();
    auto role = roleIn(serverId, userId);
    if (!role)
        throw serverNotFound();
    if (role == Role::Owner)
        throw Error(ErrorCode::BadRequest, "the owner cannot leave the server: delete it instead");

    MemberChange change { serverId, userId, *role, memberIds(loadMembers(serverId)) };
    dropMember(serverId, userId);
    return change;
}

MemberChange ChatService::removeMember(Id userId, Id serverId, Id memberId)
{
    auto lock = _db.lock();
    auto role = roleIn(serverId, userId);
    if (!role)
        throw serverNotFound();
    if (memberId == userId)
        throw Error(ErrorCode::BadRequest, "use server.leave to leave a server");
    auto target = roleIn(serverId, memberId);
    if (!target)
        throw Error(ErrorCode::NotFound, "member not found");
    const bool allowed = role == Role::Owner || (role == Role::Admin && target == Role::Member);
    if (!allowed)
        throw Error(ErrorCode::Forbidden, "only the owner, or an admin for plain members, can remove a member");

    MemberChange change { serverId, memberId, *target, memberIds(loadMembers(serverId)) };
    dropMember(serverId, memberId);
    return change;
}

MemberChange ChatService::setRole(Id userId, Id serverId, Id memberId, Role role)
{
    auto lock = _db.lock();
    auto own = roleIn(serverId, userId);
    if (!own)
        throw serverNotFound();
    if (own != Role::Owner)
        throw Error(ErrorCode::Forbidden, "only the server owner can change roles");
    if (role == Role::Owner)
        throw Error(ErrorCode::BadRequest, "role must be admin or member");
    auto target = roleIn(serverId, memberId);
    if (!target)
        throw Error(ErrorCode::NotFound, "member not found");
    if (target == Role::Owner)
        throw Error(ErrorCode::BadRequest, "the owner's role cannot change");

    auto update = _db.prepare("UPDATE server_members SET role = ?3 WHERE server_id = ?1 AND user_id = ?2");
    update.bind(1, serverId).bind(2, memberId).bind(3, toString(role));
    update.run();
    return { serverId, memberId, role, memberIds(loadMembers(serverId)) };
}

// ---- Invites ----

Invite ChatService::createInvite(
    Id userId, Id serverId, std::optional<std::int64_t> expiresInSeconds, std::optional<std::int64_t> maxUses)
{
    auto lock = _db.lock();
    if (!roleIn(serverId, userId))
        throw serverNotFound();

    Invite invite { uniqueInviteCode(), serverId, userId, nowIso8601(), std::nullopt, maxUses, 0 };
    if (expiresInSeconds)
        invite.expiresAt = isoFromNow(*expiresInSeconds);

    auto insert = _db.prepare("INSERT INTO invites (code, server_id, created_by, created_at, expires_at, max_uses) "
                              "VALUES (?1, ?2, ?3, ?4, ?5, ?6)");
    insert.bind(1, std::string_view(invite.code))
        .bind(2, serverId)
        .bind(3, userId)
        .bind(4, std::string_view(invite.createdAt))
        .bind(5, invite.expiresAt)
        .bind(6, invite.maxUses);
    insert.run();
    return invite;
}

InviteAccepted ChatService::acceptInvite(Id userId, std::string_view code)
{
    auto lock = _db.lock();
    return _db.transaction([&] {
        auto query = _db.prepare("SELECT server_id, expires_at, max_uses, uses FROM invites WHERE code = ?1");
        query.bind(1, code);
        if (!query.step())
            throw Error(ErrorCode::NotFound, "invalid or expired invite");

        const Id serverId = query.integer(0);
        const auto expiresAt = query.optionalText(1);
        const auto maxUses = query.optionalInteger(2);
        const std::int64_t uses = query.integer(3);

        InviteAccepted result;
        if (roleIn(serverId, userId)) {
            result.alreadyMember = true;
        } else {
            if ((expiresAt && *expiresAt <= nowIso8601()) || (maxUses && uses >= *maxUses))
                throw Error(ErrorCode::NotFound, "invalid or expired invite");

            auto member = _db.prepare(
                "INSERT INTO server_members (server_id, user_id, role, joined_at) VALUES (?1, ?2, 'member', ?3)");
            member.bind(1, serverId).bind(2, userId).bind(3, std::string_view(nowIso8601()));
            member.run();

            auto use = _db.prepare("UPDATE invites SET uses = uses + 1 WHERE code = ?1");
            use.bind(1, code);
            use.run();
        }

        result.server = loadServer(serverId);
        result.channels = loadServerChannels(serverId);
        return result;
    });
}

// ---- Channels ----

Channel ChatService::createChannel(Id userId, Id serverId, const std::string& name)
{
    auto lock = _db.lock();
    auto role = roleIn(serverId, userId);
    if (!role)
        throw serverNotFound();
    if (!canManage(role))
        throw Error(ErrorCode::Forbidden, "only the server owner or an admin can create channels");

    auto insert
        = _db.prepare("INSERT INTO channels (server_id, kind, name, position, created_at) VALUES (?1, 'text', ?2, "
                      "(SELECT COALESCE(MAX(position), -1) + 1 FROM channels WHERE server_id = ?1), ?3)");
    insert.bind(1, serverId).bind(2, std::string_view(name)).bind(3, std::string_view(nowIso8601()));
    insert.run();
    return loadChannel(_db.lastInsertId());
}

Channel ChatService::deleteChannel(Id userId, Id channelId)
{
    auto lock = _db.lock();
    Channel channel = readableChannel(userId, channelId);
    if (!channel.serverId)
        throw Error(ErrorCode::BadRequest, "direct-message channels cannot be deleted");
    if (!canManage(roleIn(*channel.serverId, userId)))
        throw Error(ErrorCode::Forbidden, "only the server owner or an admin can delete channels");

    auto remove = _db.prepare("DELETE FROM channels WHERE id = ?1");
    remove.bind(1, channelId);
    remove.run();
    return channel;
}

DmOpened ChatService::openDm(Id userId, std::vector<Id> otherUserIds)
{
    std::sort(otherUserIds.begin(), otherUserIds.end());
    otherUserIds.erase(std::unique(otherUserIds.begin(), otherUserIds.end()), otherUserIds.end());
    std::erase(otherUserIds, userId);
    if (otherUserIds.empty() || otherUserIds.size() + 1 > limits::maxDmMembers)
        throw Error(
            ErrorCode::BadRequest, std::format("a direct message needs 1 to {} other users", limits::maxDmMembers - 1));

    std::vector<Id> members = otherUserIds;
    members.push_back(userId);
    std::sort(members.begin(), members.end());
    json::array memberArray;
    for (Id id : members)
        memberArray.emplace_back(id);
    const std::string membersJson = json::serialize(memberArray);

    auto lock = _db.lock();
    return _db.transaction([&] {
        auto known = _db.prepare(
            "SELECT COUNT(*) FROM users WHERE deleted_at IS NULL AND id IN (SELECT value FROM json_each(?1))");
        known.bind(1, std::string_view(membersJson));
        known.step();
        if (static_cast<std::size_t>(known.integer(0)) != members.size())
            throw Error(ErrorCode::NotFound, "user not found");

        // An existing conversation with exactly these members is reused.
        auto existing = _db.prepare("SELECT cm.channel_id FROM channel_members cm "
                                    "JOIN channels c ON c.id = cm.channel_id AND c.kind = 'dm' "
                                    "GROUP BY cm.channel_id "
                                    "HAVING COUNT(*) = ?2 "
                                    "AND SUM(cm.user_id IN (SELECT value FROM json_each(?1))) = ?2 "
                                    "ORDER BY cm.channel_id LIMIT 1");
        existing.bind(1, std::string_view(membersJson)).bind(2, static_cast<std::int64_t>(members.size()));
        if (existing.step())
            return DmOpened { loadChannel(existing.integer(0)), false };

        auto channel = _db.prepare(
            "INSERT INTO channels (server_id, kind, name, position, created_at) VALUES (NULL, 'dm', '', 0, ?1)");
        channel.bind(1, std::string_view(nowIso8601()));
        channel.run();
        const Id channelId = _db.lastInsertId();

        auto member = _db.prepare("INSERT INTO channel_members (channel_id, user_id) VALUES (?1, ?2)");
        for (Id id : members) {
            member.reset();
            member.bind(1, channelId).bind(2, id);
            member.run();
        }
        return DmOpened { loadChannel(channelId), true };
    });
}

// ---- Messages ----

MessagePage ChatService::messages(Id userId, Id channelId, std::optional<Id> before, std::size_t limit)
{
    limit = std::clamp<std::size_t>(limit, 1, limits::maxPageSize);

    auto lock = _db.lock();
    readableChannel(userId, channelId);

    auto query = _db.prepare(std::format("SELECT {} FROM messages WHERE channel_id = ?1 AND deleted_at IS NULL "
                                         "AND (?2 IS NULL OR id < ?2) ORDER BY id DESC LIMIT ?3",
        messageColumns));
    query.bind(1, channelId).bind(2, before).bind(3, static_cast<std::int64_t>(limit + 1));

    MessagePage page;
    while (query.step())
        page.messages.push_back(readMessage(query));
    if (page.messages.size() > limit) {
        page.hasMore = true;
        page.messages.pop_back();
    }
    std::reverse(page.messages.begin(), page.messages.end());
    return page;
}

PostedMessage ChatService::sendMessage(
    Id userId, Id channelId, const std::string& content, std::optional<std::string> clientId)
{
    auto lock = _db.lock();
    Channel channel = readableChannel(userId, channelId);

    if (clientId) {
        auto existing = _db.prepare(
            std::format("SELECT {} FROM messages WHERE author_id = ?1 AND client_id = ?2", messageColumns));
        existing.bind(1, userId).bind(2, std::string_view(*clientId));
        if (existing.step()) {
            Message message = readMessage(existing);
            if (message.channelId != channelId)
                throw Error(ErrorCode::BadRequest, "clientId is already used in another channel");
            return { std::move(message), std::move(channel.memberIds), true };
        }
    }

    Message message { 0, channelId, userId, content, nowIso8601(), std::nullopt, clientId };
    auto insert = _db.prepare("INSERT INTO messages (channel_id, author_id, content, created_at, client_id) "
                              "VALUES (?1, ?2, ?3, ?4, ?5)");
    insert.bind(1, channelId)
        .bind(2, userId)
        .bind(3, std::string_view(content))
        .bind(4, std::string_view(message.createdAt))
        .bind(5, clientId);
    insert.run();
    message.id = _db.lastInsertId();
    return { std::move(message), std::move(channel.memberIds) };
}

PostedMessage ChatService::editMessage(Id userId, Id messageId, const std::string& content)
{
    auto lock = _db.lock();
    Message message = loadMessage(messageId);
    Channel channel = readableChannel(userId, message.channelId);
    if (message.authorId != userId)
        throw Error(ErrorCode::Forbidden, "only the author can edit this message");

    message.content = content;
    message.editedAt = nowIso8601();
    auto update = _db.prepare("UPDATE messages SET content = ?2, edited_at = ?3 WHERE id = ?1");
    update.bind(1, messageId).bind(2, std::string_view(content)).bind(3, message.editedAt);
    update.run();
    return { std::move(message), std::move(channel.memberIds) };
}

DeletedMessage ChatService::deleteMessage(Id userId, Id messageId)
{
    auto lock = _db.lock();
    Message message = loadMessage(messageId);
    Channel channel = readableChannel(userId, message.channelId);
    const bool moderator = channel.serverId && canManage(roleIn(*channel.serverId, userId));
    if (message.authorId != userId && !moderator)
        throw Error(ErrorCode::Forbidden, "only the author or a server moderator can delete this message");

    // The row is kept (ids stay stable) but the content is erased.
    auto update = _db.prepare("UPDATE messages SET content = '', deleted_at = ?2 WHERE id = ?1");
    update.bind(1, messageId).bind(2, std::string_view(nowIso8601()));
    update.run();
    return { message.channelId, messageId, std::move(channel.memberIds) };
}

} // namespace relay
