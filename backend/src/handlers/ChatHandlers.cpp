#include "relay/Router.hpp"
#include "relay/services/ChatService.hpp"

#include <algorithm>

namespace json = boost::json;

namespace relay {

namespace {
    constexpr std::int64_t maxInviteLifetime = std::int64_t { 60 } * 60 * 24 * 30; // 30 days
    constexpr std::int64_t maxInviteUses = 1000;

    template <typename T> json::array toArray(const std::vector<T>& items)
    {
        json::array array;
        for (const auto& item : items)
            array.emplace_back(toJson(item));
        return array;
    }

    ChatService& chat(Call& call)
    {
        return call.services.chat;
    }

    // server.list {} -> {servers}
    json::object listServers(Call& call)
    {
        return { { "servers", toArray(chat(call).serversOf(call.userId())) } };
    }

    // server.create {name} -> {server, channels}
    json::object createServer(Call& call)
    {
        auto name = validateName(requireString(call.payload(), "name"), limits::maxEntityName, "server name");
        auto created = chat(call).createServer(call.userId(), name);
        json::object data { { "server", toJson(created.server) },
            { "channels", json::array { toJson(created.general) } } };
        call.emit({ call.userId() }, "server.created", data);
        return data;
    }

    // server.delete {serverId} -> {}
    json::object deleteServer(Call& call)
    {
        auto deleted = chat(call).deleteServer(call.userId(), requireId(call.payload(), "serverId"));
        call.emit(std::move(deleted.formerMembers), "server.deleted", { { "serverId", deleted.serverId } });
        return {};
    }

    // invite.create {serverId, expiresInSeconds?, maxUses?} -> {invite}
    json::object createInvite(Call& call)
    {
        const auto& payload = call.payload();
        auto invite = chat(call).createInvite(call.userId(), requireId(payload, "serverId"),
            optionalInteger(payload, "expiresInSeconds", 60, maxInviteLifetime),
            optionalInteger(payload, "maxUses", 1, maxInviteUses));
        return { { "invite", toJson(invite) } };
    }

    // invite.accept {code} -> {server, channels}
    json::object acceptInvite(Call& call)
    {
        auto code = requireString(call.payload(), "code");
        auto accepted = chat(call).acceptInvite(call.userId(), code);
        json::object data { { "server", toJson(accepted.server) }, { "channels", toArray(accepted.channels) } };
        if (!accepted.alreadyMember) {
            auto members = accepted.server.members;
            auto newcomer = std::find_if(
                members.begin(), members.end(), [&](const Member& m) { return m.userId == call.userId(); });
            std::vector<Id> recipients;
            recipients.reserve(members.size());
            for (const auto& member : members)
                recipients.push_back(member.userId);
            call.emit(std::move(recipients), "server.member_joined",
                { { "serverId", accepted.server.id }, { "userId", call.userId() },
                    { "role", toString(newcomer != members.end() ? newcomer->role : Role::Member) } });
        }
        return data;
    }

    void emitMemberLeft(Call& call, MemberChange change)
    {
        call.emit(std::move(change.recipients), "server.member_left",
            { { "serverId", change.serverId }, { "userId", change.userId } });
    }

    // server.leave {serverId} -> {}
    json::object leaveServer(Call& call)
    {
        emitMemberLeft(call, chat(call).leaveServer(call.userId(), requireId(call.payload(), "serverId")));
        return {};
    }

    // member.remove {serverId, userId} -> {}
    json::object removeMember(Call& call)
    {
        const auto& payload = call.payload();
        emitMemberLeft(
            call, chat(call).removeMember(call.userId(), requireId(payload, "serverId"), requireId(payload, "userId")));
        return {};
    }

    // member.setRole {serverId, userId, role} -> {}
    json::object setRole(Call& call)
    {
        const auto& payload = call.payload();
        const auto roleName = requireString(payload, "role");
        if (roleName != "admin" && roleName != "member")
            throw Error(ErrorCode::BadRequest, R"('role' must be "admin" or "member")");
        auto change = chat(call).setRole(
            call.userId(), requireId(payload, "serverId"), requireId(payload, "userId"), parseRole(roleName));
        call.emit(std::move(change.recipients), "server.member_updated",
            { { "serverId", change.serverId }, { "userId", change.userId }, { "role", toString(change.role) } });
        return {};
    }

    // channel.list {} -> {channels}
    json::object listChannels(Call& call)
    {
        return { { "channels", toArray(chat(call).channelsOf(call.userId())) } };
    }

    // channel.create {serverId, name} -> {channel}
    json::object createChannel(Call& call)
    {
        const auto& payload = call.payload();
        auto name = validateName(requireString(payload, "name"), limits::maxEntityName, "channel name");
        auto channel = chat(call).createChannel(call.userId(), requireId(payload, "serverId"), name);
        call.emit(channel.memberIds, "channel.created", { { "channel", toJson(channel) } });
        return { { "channel", toJson(channel) } };
    }

    // channel.delete {channelId} -> {}
    json::object deleteChannel(Call& call)
    {
        auto channel = chat(call).deleteChannel(call.userId(), requireId(call.payload(), "channelId"));
        call.emit(channel.memberIds, "channel.deleted",
            { { "channelId", channel.id },
                { "serverId", channel.serverId ? json::value(*channel.serverId) : nullptr } });
        return {};
    }

    // dm.open {userIds} -> {channel, created}
    json::object openDm(Call& call)
    {
        const auto& ids = requireArray(call.payload(), "userIds");
        if (ids.size() > limits::maxDmMembers)
            throw Error(ErrorCode::BadRequest, "too many users");
        std::vector<Id> others;
        for (const auto& value : ids) {
            json::object wrapper { { "id", value } };
            others.push_back(requireId(wrapper, "id"));
        }
        auto opened = chat(call).openDm(call.userId(), std::move(others));
        if (opened.created)
            call.emit(opened.channel.memberIds, "channel.created", { { "channel", toJson(opened.channel) } });
        return { { "channel", toJson(opened.channel) }, { "created", opened.created } };
    }

    // message.list {channelId, before?, limit?} -> {messages, hasMore}
    json::object listMessages(Call& call)
    {
        const auto& payload = call.payload();
        auto limit = optionalInteger(payload, "limit", 1, static_cast<std::int64_t>(limits::maxPageSize));
        auto page = chat(call).messages(call.userId(), requireId(payload, "channelId"), optionalId(payload, "before"),
            static_cast<std::size_t>(limit.value_or(static_cast<std::int64_t>(limits::defaultPageSize))));
        return { { "messages", toArray(page.messages) }, { "hasMore", page.hasMore } };
    }

    // message.send {channelId, content, clientId?} -> {message}
    json::object sendMessage(Call& call)
    {
        const auto& payload = call.payload();
        std::optional<std::string> clientId;
        if (auto value = optionalString(payload, "clientId"))
            clientId = validateClientId(*value);
        auto posted = chat(call).sendMessage(call.userId(), requireId(payload, "channelId"),
            validateMessage(requireString(payload, "content")), std::move(clientId));
        auto message = toJson(posted.message);
        // A message sent again was already announced the first time.
        if (!posted.duplicate)
            call.emit(std::move(posted.recipients), "message.created", { { "message", message } });
        return { { "message", std::move(message) } };
    }

    // message.edit {messageId, content} -> {message}
    json::object editMessage(Call& call)
    {
        const auto& payload = call.payload();
        auto posted = chat(call).editMessage(
            call.userId(), requireId(payload, "messageId"), validateMessage(requireString(payload, "content")));
        auto message = toJson(posted.message);
        call.emit(std::move(posted.recipients), "message.updated", { { "message", message } });
        return { { "message", std::move(message) } };
    }

    // message.delete {messageId} -> {}
    json::object deleteMessage(Call& call)
    {
        auto deleted = chat(call).deleteMessage(call.userId(), requireId(call.payload(), "messageId"));
        call.emit(std::move(deleted.recipients), "message.deleted",
            { { "channelId", deleted.channelId }, { "messageId", deleted.messageId } });
        return {};
    }
} // namespace

void addChatRoutes(Router& router)
{
    router.add("server.list", { listServers });
    router.add("server.create", { createServer });
    router.add("server.delete", { deleteServer });
    router.add("invite.create", { createInvite });
    router.add("invite.accept", { acceptInvite });
    router.add("server.leave", { leaveServer });
    router.add("member.remove", { removeMember });
    router.add("member.setRole", { setRole });
    router.add("channel.list", { listChannels });
    router.add("channel.create", { createChannel });
    router.add("channel.delete", { deleteChannel });
    router.add("dm.open", { openDm });
    router.add("message.list", { listMessages });
    router.add("message.send", { sendMessage });
    router.add("message.edit", { editMessage });
    router.add("message.delete", { deleteMessage });
}

} // namespace relay
