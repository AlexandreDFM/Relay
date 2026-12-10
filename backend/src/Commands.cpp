#include "relay/Commands.hpp"

#include "relay/Log.hpp"
#include "relay/SessionRegistry.hpp"
#include "relay/Store.hpp"

namespace json = boost::json;

namespace relay {

namespace {
    CommandResult ok(json::object body = {})
    {
        return { formatReply(Status::Ok, body), std::nullopt, {} };
    }

    json::array toArray(const auto& items)
    {
        json::array array;
        for (const auto& item : items)
            array.emplace_back(toJson(item));
        return array;
    }

    Event messageEvent(std::string_view type, const MessageResult& result)
    {
        return { result.recipients,
            formatEvent({ { "event", type }, { "serverId", result.serverId }, { "chatId", result.message.chatId },
                { "message", toJson(result.message) } }) };
    }

    bool requiresAuthentication(Opcode opcode)
    {
        return opcode != Opcode::Login && opcode != Opcode::Register;
    }
} // namespace

Commands::Commands(Store& store, const SessionRegistry& registry)
    : _store(store)
    , _registry(registry)
{
}

CommandResult Commands::handle(int userId, std::string_view frame) const
{
    try {
        Request request = parseRequest(frame);
        log::debug("user {} opcode {}", userId, static_cast<int>(request.opcode));
        if (userId < 0 && requiresAuthentication(request.opcode))
            throw Error(Status::Unauthorized, "not logged in");
        return dispatch(userId, request);
    } catch (const Error& error) {
        return { formatError(error.status(), error.what()), std::nullopt, {} };
    } catch (const std::exception& error) {
        log::error("command failed: {}", error.what());
        return { formatError(Status::Internal, "internal error"), std::nullopt, {} };
    }
}

CommandResult Commands::dispatch(int userId, const Request& request) const
{
    const auto& args = request.args;

    switch (request.opcode) {
    case Opcode::Login: {
        User user = _store.authenticate(args[0], args[1]);
        CommandResult result = ok({ { "user", toJson(user, true) } });
        result.userId = user.id;
        log::info("user {} logged in", user.id);
        return result;
    }

    case Opcode::Logout: {
        CommandResult result = ok();
        result.userId = -1;
        return result;
    }

    case Opcode::Register: {
        if (userId >= 0)
            throw Error(Status::BadRequest, "already logged in");
        User user
            = _store.registerUser(validateName(args[0], limits::maxUserName, "user name"), validatePassword(args[1]));
        log::info("user {} registered", user.id);
        return ok({ { "user", toJson(user, false) } });
    }

    case Opcode::SendMessage: {
        MessageResult message = _store.addMessage(
            userId, parseId(args[0], "server id"), parseId(args[1], "chat id"), validateMessage(args[2]));
        CommandResult result = ok({ { "message", toJson(message.message) } });
        result.events.push_back(messageEvent("message.created", message));
        return result;
    }

    case Opcode::EditMessage: {
        MessageResult message = _store.editMessage(userId, parseId(args[0], "server id"), parseId(args[1], "chat id"),
            parseId(args[2], "message id"), validateMessage(args[3]));
        CommandResult result = ok({ { "message", toJson(message.message) } });
        result.events.push_back(messageEvent("message.updated", message));
        return result;
    }

    case Opcode::ListMessages: {
        auto messages = _store.messages(userId, parseId(args[0], "server id"), parseId(args[1], "chat id"),
            parseCount(args[2], limits::maxMessagesPerPage, "limit"));
        return ok({ { "messages", toArray(messages) } });
    }

    case Opcode::ListChats:
        return ok({ { "chats", toArray(_store.chatsOf(userId)) } });

    case Opcode::ListServers:
        return ok({ { "servers", toArray(_store.serversOf(userId)) } });

    case Opcode::ListUsers: {
        auto online = _registry.onlineUsers();
        json::array users;
        for (const auto& user : _store.users())
            users.emplace_back(toJson(user, online.contains(user.id)));
        return ok({ { "users", std::move(users) } });
    }

    case Opcode::CreateServer: {
        ServerInfo server = _store.createServer(userId, validateName(args[0], limits::maxEntityName, "server name"));
        return ok({ { "server", toJson(server) } });
    }

    case Opcode::CreateChat: {
        int serverId = parseId(args[0], "server id");
        Chat chat = _store.createChat(userId, serverId, validateName(args[1], limits::maxEntityName, "chat name"));
        CommandResult result = ok({ { "chat", toJson(chat) } });
        result.events.push_back(
            { chat.members, formatEvent({ { "event", "chat.created" }, { "chat", toJson(chat) } }) });
        return result;
    }

    case Opcode::DeleteServer: {
        int serverId = parseId(args[0], "server id");
        auto members = _store.deleteServer(userId, serverId);
        CommandResult result = ok({ { "serverId", serverId } });
        result.events.push_back(
            { std::move(members), formatEvent({ { "event", "server.deleted" }, { "serverId", serverId } }) });
        return result;
    }

    case Opcode::DeleteChat: {
        int serverId = parseId(args[0], "server id");
        Chat chat = _store.deleteChat(userId, serverId, parseId(args[1], "chat id"));
        CommandResult result = ok({ { "serverId", serverId }, { "chatId", chat.id } });
        result.events.push_back({ chat.members,
            formatEvent({ { "event", "chat.deleted" }, { "serverId", serverId }, { "chatId", chat.id } }) });
        return result;
    }

    case Opcode::JoinServer: {
        JoinResult join = _store.joinServer(userId, args[0]);
        CommandResult result = ok({ { "server", toJson(join.server) } });
        if (!join.recipients.empty())
            result.events.push_back({ std::move(join.recipients),
                formatEvent({ { "event", "member.joined" }, { "serverId", join.server.id }, { "userId", userId } }) });
        return result;
    }

    case Opcode::JoinChat: {
        ChatJoinResult join = _store.joinChat(userId, parseId(args[0], "server id"), args[1]);
        CommandResult result = ok({ { "chat", toJson(join.chat) } });
        if (!join.recipients.empty())
            result.events.push_back({ std::move(join.recipients),
                formatEvent({ { "event", "member.joined" }, { "serverId", join.chat.serverId },
                    { "chatId", join.chat.id }, { "userId", userId } }) });
        return result;
    }
    }

    throw Error(Status::BadRequest, "unknown opcode");
}

} // namespace relay
