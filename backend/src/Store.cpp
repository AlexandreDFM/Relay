#include "relay/Store.hpp"

#include "relay/Log.hpp"
#include "relay/Protocol.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <format>
#include <fstream>
#include <random>
#include <sstream>

namespace json = boost::json;
namespace fs = std::filesystem;

namespace relay {

namespace {
    // ---- JSON reading helpers (accept both the legacy string format and real numbers) ----

    int readInt(const json::value& value, int fallback = -1)
    {
        if (value.is_int64())
            return static_cast<int>(value.get_int64());
        if (value.is_uint64())
            return static_cast<int>(value.get_uint64());
        if (value.is_string()) {
            std::string_view text = value.get_string();
            int result = 0;
            auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), result);
            if (!text.empty() && ec == std::errc() && ptr == text.data() + text.size())
                return result;
        }
        return fallback;
    }

    int readInt(const json::object& object, std::string_view key, int fallback = -1)
    {
        const json::value* value = object.if_contains(key);
        return value ? readInt(*value, fallback) : fallback;
    }

    std::string readString(const json::object& object, std::string_view key)
    {
        const json::value* value = object.if_contains(key);
        return (value && value->is_string()) ? std::string(value->get_string()) : std::string();
    }

    /// Legacy files store empty lists as "" (Boost.PropertyTree limitation).
    std::vector<int> readIntList(const json::object& object, std::string_view key)
    {
        std::vector<int> result;
        const json::value* value = object.if_contains(key);
        if (!value || !value->is_array())
            return result;
        for (const auto& item : value->get_array()) {
            int id = readInt(item);
            if (id >= 0 && std::find(result.begin(), result.end(), id) == result.end())
                result.push_back(id);
        }
        return result;
    }

    const json::array* readArray(const json::value& root, std::string_view key)
    {
        if (!root.is_object())
            return nullptr;
        const json::value* value = root.get_object().if_contains(key);
        return (value && value->is_array()) ? &value->get_array() : nullptr;
    }

    /// Converts the legacy "YYYY-MM-DD HH:MM:SS" (server local time) to ISO 8601 without zone.
    std::string normalizeTime(std::string time)
    {
        if (time.size() == 19 && time[10] == ' ')
            time[10] = 'T';
        return time;
    }

    bool isRandomInvite(std::string_view invite)
    {
        return invite.size() >= 10
            && std::all_of(invite.begin(), invite.end(), [](unsigned char c) { return std::isalnum(c); });
    }

    // ---- File helpers ----

    json::value readJsonFile(const fs::path& path)
    {
        std::ifstream input(path, std::ios::binary);
        if (!input)
            return json::object();
        std::stringstream buffer;
        buffer << input.rdbuf();
        boost::system::error_code ec;
        json::value value = json::parse(buffer.str(), ec);
        if (ec)
            throw std::runtime_error(std::format("cannot parse {}: {}", path.string(), ec.message()));
        return value;
    }

    void writePretty(std::ostream& os, const json::value& value, std::string& indent)
    {
        if (value.is_object() && !value.get_object().empty()) {
            const auto& object = value.get_object();
            os << "{\n";
            indent.append(4, ' ');
            for (auto it = object.begin(); it != object.end();) {
                os << indent << json::serialize(json::value(it->key())) << ": ";
                writePretty(os, it->value(), indent);
                os << (++it != object.end() ? ",\n" : "\n");
            }
            indent.resize(indent.size() - 4);
            os << indent << '}';
        } else if (value.is_array() && !value.get_array().empty()) {
            const auto& array = value.get_array();
            os << "[\n";
            indent.append(4, ' ');
            for (auto it = array.begin(); it != array.end();) {
                os << indent;
                writePretty(os, *it, indent);
                os << (++it != array.end() ? ",\n" : "\n");
            }
            indent.resize(indent.size() - 4);
            os << indent << ']';
        } else {
            os << json::serialize(value);
        }
    }

    void writeJsonFile(const fs::path& path, const json::value& value)
    {
        fs::path temporary = path;
        temporary += ".tmp";
        {
            std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
            if (!output)
                throw std::runtime_error(std::format("cannot write {}", temporary.string()));
            std::string indent;
            writePretty(output, value, indent);
            output << '\n';
            if (!output.flush())
                throw std::runtime_error(std::format("cannot write {}", temporary.string()));
        }
        fs::rename(temporary, path);
    }

    json::array toArray(const std::vector<int>& ids)
    {
        json::array array;
        for (int id : ids)
            array.emplace_back(id);
        return array;
    }

    bool contains(const std::vector<int>& ids, int id)
    {
        return std::find(ids.begin(), ids.end(), id) != ids.end();
    }

    void addUnique(std::vector<int>& ids, int id)
    {
        if (!contains(ids, id))
            ids.push_back(id);
    }

    void removeValue(std::vector<int>& ids, int id)
    {
        ids.erase(std::remove(ids.begin(), ids.end(), id), ids.end());
    }

    bool equalsIgnoreCase(std::string_view a, std::string_view b)
    {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
            return std::tolower(x) == std::tolower(y);
        });
    }
} // namespace

// ---- Free functions ----

std::string nowIso8601()
{
    return std::format("{:%FT%TZ}", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
}

std::string randomToken(std::size_t length)
{
    static constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    std::random_device device;
    std::uniform_int_distribution<std::size_t> pick(0, alphabet.size() - 1);
    std::string token;
    token.reserve(length);
    for (std::size_t i = 0; i < length; ++i)
        token += alphabet[pick(device)];
    return token;
}

json::object toJson(const User& user, bool online)
{
    return { { "id", user.id }, { "name", user.name }, { "online", online } };
}

json::object toJson(const ServerInfo& server)
{
    return { { "id", server.id }, { "name", server.name }, { "invite", server.invite }, { "owner", server.owner },
        { "members", toArray(server.members) }, { "chats", toArray(server.chats) } };
}

json::object toJson(const Chat& chat)
{
    return { { "id", chat.id }, { "name", chat.name }, { "invite", chat.invite }, { "owner", chat.owner },
        { "members", toArray(chat.members) }, { "serverId", chat.serverId } };
}

json::object toJson(const Message& message)
{
    json::object object { { "id", message.id }, { "chatId", message.chatId }, { "authorId", message.authorId },
        { "content", message.content }, { "createdAt", message.createdAt } };
    if (message.editedAt.empty())
        object["editedAt"] = nullptr;
    else
        object["editedAt"] = message.editedAt;
    return object;
}

// ---- Store ----

void Store::seedIfEmpty(const fs::path& dataDir, const fs::path& seedDir)
{
    if (fs::exists(dataDir / "User.json"))
        return;

    fs::create_directories(dataDir / "Chats");
    if (fs::is_directory(seedDir)) {
        fs::copy(seedDir, dataDir, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
        fs::remove(dataDir / "README.md");
        log::info("Initialized data directory {} from seed {}", dataDir.string(), seedDir.string());
    } else {
        log::warn("Seed directory {} not found, starting with an empty database", seedDir.string());
    }
}

Store::Store(fs::path dataDir)
    : _dataDir(std::move(dataDir))
{
    fs::create_directories(_dataDir / "Chats");
    load();
}

void Store::load()
{
    std::lock_guard lock(_mutex);

    std::map<int, std::vector<int>> legacyUserServers;
    std::map<int, std::vector<int>> legacyUserChats;

    json::value usersRoot = readJsonFile(_dataDir / "User.json");
    if (const auto* users = readArray(usersRoot, "users")) {
        for (const auto& item : *users) {
            if (!item.is_object())
                continue;
            const auto& object = item.get_object();
            User user { readInt(object, "id"), readString(object, "name"), readString(object, "password") };
            if (user.id < 0 || user.name.empty())
                continue;
            legacyUserServers[user.id] = readIntList(object, "list_serv");
            legacyUserChats[user.id] = readIntList(object, "list_chats");
            _users[user.id] = std::move(user);
        }
        _nextUserId = readInt(usersRoot.get_object(), "nb_user", 0);
    }

    json::value serversRoot = readJsonFile(_dataDir / "Servers.json");
    if (const auto* servers = readArray(serversRoot, "servers")) {
        for (const auto& item : *servers) {
            if (!item.is_object())
                continue;
            const auto& object = item.get_object();
            ServerInfo server;
            server.id = readInt(object, "id");
            server.name = readString(object, "name");
            server.invite = readString(object, "invite");
            server.owner = readInt(object, "owner");
            server.members = readIntList(object, "aut_user");
            server.chats = readIntList(object, "chats");
            if (server.id >= 0)
                _servers[server.id] = std::move(server);
        }
        _nextServerId = readInt(serversRoot.get_object(), "nb_serv", 0);
    }

    json::value chatsRoot = readJsonFile(_dataDir / "Chats.json");
    if (const auto* chats = readArray(chatsRoot, "chats")) {
        for (const auto& item : *chats) {
            if (!item.is_object())
                continue;
            const auto& object = item.get_object();
            Chat chat;
            chat.id = readInt(object, "id");
            chat.name = readString(object, "name");
            chat.invite = readString(object, "invite");
            chat.owner = readInt(object, "owner");
            chat.members = readIntList(object, "aut_user");
            if (chat.id >= 0)
                _chats[chat.id] = std::move(chat);
        }
        _nextChatId = readInt(chatsRoot.get_object(), "nb_chat", 0);
    }

    // Older files duplicated memberships in User.json: merge them into servers and chats.
    for (const auto& [userId, serverIds] : legacyUserServers)
        for (int serverId : serverIds)
            if (auto it = _servers.find(serverId); it != _servers.end())
                addUnique(it->second.members, userId);
    for (const auto& [userId, chatIds] : legacyUserChats)
        for (int chatId : chatIds)
            if (auto it = _chats.find(chatId); it != _chats.end())
                addUnique(it->second.members, userId);

    // Drop references to unknown users or chats, link chats to their server.
    for (auto& [id, server] : _servers) {
        std::erase_if(server.members, [this](int userId) { return !_users.contains(userId); });
        std::erase_if(server.chats, [this](int chatId) { return !_chats.contains(chatId); });
        if (server.owner < 0 || !contains(server.members, server.owner))
            server.owner = server.members.empty() ? -1 : server.members.front();
        for (int chatId : server.chats) {
            Chat& chat = _chats[chatId];
            chat.serverId = id;
            for (int member : server.members)
                addUnique(chat.members, member);
        }
    }
    for (auto& [id, chat] : _chats) {
        std::erase_if(chat.members, [this](int userId) { return !_users.contains(userId); });
        if (chat.owner < 0 || !_users.contains(chat.owner))
            chat.owner = chat.members.empty() ? -1 : chat.members.front();
    }

    // Legacy invites ("invite 0", "invite_chat 3") were guessable: replace them.
    for (auto& [id, server] : _servers)
        if (!isRandomInvite(server.invite))
            server.invite = uniqueInvite();
    for (auto& [id, chat] : _chats)
        if (!isRandomInvite(chat.invite))
            chat.invite = uniqueInvite();

    // Identifiers are never reused, even after a deletion.
    if (!_users.empty())
        _nextUserId = std::max(_nextUserId, _users.rbegin()->first + 1);
    if (!_servers.empty())
        _nextServerId = std::max(_nextServerId, _servers.rbegin()->first + 1);
    if (!_chats.empty())
        _nextChatId = std::max(_nextChatId, _chats.rbegin()->first + 1);

    // Rewrite the files in the current format.
    saveUsers();
    saveServers();
    saveChats();

    log::info("Loaded {} user(s), {} server(s), {} chat(s) from {}", _users.size(), _servers.size(), _chats.size(),
        _dataDir.string());
}

void Store::saveUsers() const
{
    json::array users;
    for (const auto& [id, user] : _users) {
        std::vector<int> servers;
        for (const auto& [serverId, server] : _servers)
            if (contains(server.members, id))
                servers.push_back(serverId);
        std::vector<int> chats;
        for (const auto& [chatId, chat] : _chats)
            if (contains(chat.members, id))
                chats.push_back(chatId);
        users.emplace_back(json::object { { "id", user.id }, { "name", user.name }, { "password", user.password },
            { "list_serv", toArray(servers) }, { "list_chats", toArray(chats) } });
    }
    writeJsonFile(_dataDir / "User.json", json::object { { "nb_user", _nextUserId }, { "users", std::move(users) } });
}

void Store::saveServers() const
{
    json::array servers;
    for (const auto& [id, server] : _servers)
        servers.emplace_back(json::object { { "id", server.id }, { "name", server.name }, { "invite", server.invite },
            { "owner", server.owner }, { "aut_user", toArray(server.members) }, { "chats", toArray(server.chats) } });
    writeJsonFile(
        _dataDir / "Servers.json", json::object { { "nb_serv", _nextServerId }, { "servers", std::move(servers) } });
}

void Store::saveChats() const
{
    json::array chats;
    for (const auto& [id, chat] : _chats)
        chats.emplace_back(json::object { { "id", chat.id }, { "name", chat.name }, { "invite", chat.invite },
            { "owner", chat.owner }, { "aut_user", toArray(chat.members) } });
    writeJsonFile(_dataDir / "Chats.json", json::object { { "nb_chat", _nextChatId }, { "chats", std::move(chats) } });
}

fs::path Store::logPath(int chatId) const
{
    return _dataDir / "Chats" / (std::to_string(chatId) + ".json");
}

void Store::saveLog(int chatId, const ChatLog& log) const
{
    json::array messages;
    for (const auto& message : log.messages) {
        json::object object { { "id", message.id }, { "time", message.createdAt }, { "data", message.content },
            { "aut", message.authorId } };
        if (!message.editedAt.empty())
            object["edited"] = message.editedAt;
        messages.emplace_back(std::move(object));
    }
    writeJsonFile(logPath(chatId), json::object { { "nb_mesg", log.nextId }, { "messages", std::move(messages) } });
}

Store::ChatLog& Store::log(int chatId)
{
    ChatLog& log = _logs[chatId];
    if (log.loaded)
        return log;

    json::value root = readJsonFile(logPath(chatId));
    if (const auto* messages = readArray(root, "messages")) {
        for (const auto& item : *messages) {
            if (!item.is_object())
                continue;
            const auto& object = item.get_object();
            Message message;
            message.id = readInt(object, "id");
            message.chatId = chatId;
            message.authorId = readInt(object, "aut");
            message.content = readString(object, "data");
            message.createdAt = normalizeTime(readString(object, "time"));
            message.editedAt = normalizeTime(readString(object, "edited"));
            if (message.id >= 0)
                log.messages.push_back(std::move(message));
        }
        log.nextId = readInt(root.get_object(), "nb_mesg", 0);
    }
    std::sort(log.messages.begin(), log.messages.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    if (!log.messages.empty())
        log.nextId = std::max(log.nextId, log.messages.back().id + 1);
    log.loaded = true;
    return log;
}

std::string Store::uniqueInvite() const
{
    for (;;) {
        std::string invite = randomToken(12);
        bool used
            = std::any_of(_servers.begin(), _servers.end(), [&](const auto& s) { return s.second.invite == invite; })
            || std::any_of(_chats.begin(), _chats.end(), [&](const auto& c) { return c.second.invite == invite; });
        if (!used)
            return invite;
    }
}

ServerInfo& Store::server(int serverId)
{
    auto it = _servers.find(serverId);
    if (it == _servers.end())
        throw Error(Status::NotFound, "server not found");
    return it->second;
}

Chat& Store::accessibleChat(int userId, int serverId, int chatId)
{
    auto it = _chats.find(chatId);
    if (it == _chats.end() || it->second.serverId != serverId)
        throw Error(Status::NotFound, "chat not found");
    Chat& chat = it->second;
    if (serverId != noServer && !contains(server(serverId).members, userId))
        throw Error(Status::Forbidden, "not a member of this server");
    if (!contains(chat.members, userId))
        throw Error(Status::Forbidden, "not a member of this chat");
    return chat;
}

User Store::authenticate(std::string_view name, std::string_view password) const
{
    std::lock_guard lock(_mutex);
    for (const auto& [id, user] : _users)
        if (user.name == name && user.password == password)
            return user;
    throw Error(Status::Unauthorized, "invalid credentials");
}

User Store::registerUser(const std::string& name, const std::string& password)
{
    std::lock_guard lock(_mutex);
    for (const auto& [id, user] : _users)
        if (equalsIgnoreCase(user.name, name))
            throw Error(Status::Conflict, "user name already taken");

    User user { _nextUserId++, name, password };
    _users[user.id] = user;
    saveUsers();
    return user;
}

std::vector<User> Store::users() const
{
    std::lock_guard lock(_mutex);
    std::vector<User> result;
    for (const auto& [id, user] : _users)
        result.push_back(user);
    return result;
}

std::vector<ServerInfo> Store::serversOf(int userId) const
{
    std::lock_guard lock(_mutex);
    std::vector<ServerInfo> result;
    for (const auto& [id, server] : _servers)
        if (contains(server.members, userId))
            result.push_back(server);
    return result;
}

std::vector<Chat> Store::chatsOf(int userId) const
{
    std::lock_guard lock(_mutex);
    std::vector<Chat> result;
    for (const auto& [id, chat] : _chats)
        if (contains(chat.members, userId))
            result.push_back(chat);
    return result;
}

std::vector<Message> Store::messages(int userId, int serverId, int chatId, std::size_t limit)
{
    std::lock_guard lock(_mutex);
    accessibleChat(userId, serverId, chatId);
    const auto& messages = log(chatId).messages;
    auto first = messages.size() > limit ? messages.end() - static_cast<std::ptrdiff_t>(limit) : messages.begin();
    return { first, messages.end() };
}

MessageResult Store::addMessage(int userId, int serverId, int chatId, const std::string& content)
{
    std::lock_guard lock(_mutex);
    Chat& chat = accessibleChat(userId, serverId, chatId);
    ChatLog& chatLog = log(chatId);

    Message message { chatLog.nextId++, chatId, userId, content, nowIso8601(), {} };
    chatLog.messages.push_back(message);
    saveLog(chatId, chatLog);
    return { std::move(message), serverId, chat.members };
}

MessageResult Store::editMessage(int userId, int serverId, int chatId, int messageId, const std::string& content)
{
    std::lock_guard lock(_mutex);
    Chat& chat = accessibleChat(userId, serverId, chatId);
    ChatLog& chatLog = log(chatId);

    auto it = std::find_if(
        chatLog.messages.begin(), chatLog.messages.end(), [&](const Message& m) { return m.id == messageId; });
    if (it == chatLog.messages.end())
        throw Error(Status::NotFound, "message not found");
    if (it->authorId != userId)
        throw Error(Status::Forbidden, "only the author can edit this message");

    it->content = content;
    it->editedAt = nowIso8601();
    saveLog(chatId, chatLog);
    return { *it, serverId, chat.members };
}

ServerInfo Store::createServer(int userId, const std::string& name)
{
    std::lock_guard lock(_mutex);

    ServerInfo server { _nextServerId++, name, uniqueInvite(), userId, { userId }, {} };

    // Every server starts with a "general" chat.
    Chat general { _nextChatId++, "general", uniqueInvite(), userId, { userId }, server.id };
    server.chats.push_back(general.id);
    _chats[general.id] = general;
    _servers[server.id] = server;

    ChatLog& chatLog = _logs[general.id];
    chatLog.loaded = true;
    saveLog(general.id, chatLog);
    saveChats();
    saveServers();
    saveUsers();
    return server;
}

Chat Store::createChat(int userId, int serverId, const std::string& name)
{
    std::lock_guard lock(_mutex);

    Chat chat { _nextChatId, name, uniqueInvite(), userId, { userId }, serverId };
    if (serverId != noServer) {
        ServerInfo& target = server(serverId);
        if (target.owner != userId)
            throw Error(Status::Forbidden, "only the server owner can create chats");
        chat.members = target.members;
        target.chats.push_back(chat.id);
    }
    ++_nextChatId;
    _chats[chat.id] = chat;

    ChatLog& chatLog = _logs[chat.id];
    chatLog.loaded = true;
    saveLog(chat.id, chatLog);
    saveChats();
    if (serverId != noServer)
        saveServers();
    saveUsers();
    return chat;
}

std::vector<int> Store::deleteServer(int userId, int serverId)
{
    std::lock_guard lock(_mutex);
    ServerInfo& target = server(serverId);
    if (!contains(target.members, userId))
        throw Error(Status::NotFound, "server not found");
    if (target.owner != userId)
        throw Error(Status::Forbidden, "only the server owner can delete it");

    std::vector<int> members = target.members;
    for (int chatId : target.chats) {
        _chats.erase(chatId);
        _logs.erase(chatId);
        std::error_code ec;
        fs::remove(logPath(chatId), ec);
    }
    _servers.erase(serverId);

    saveChats();
    saveServers();
    saveUsers();
    return members;
}

Chat Store::deleteChat(int userId, int serverId, int chatId)
{
    std::lock_guard lock(_mutex);
    Chat chat = accessibleChat(userId, serverId, chatId);

    if (serverId != noServer) {
        ServerInfo& target = server(serverId);
        if (target.owner != userId)
            throw Error(Status::Forbidden, "only the server owner can delete chats");
        removeValue(target.chats, chatId);
    } else if (chat.owner != userId) {
        throw Error(Status::Forbidden, "only the chat owner can delete it");
    }

    _chats.erase(chatId);
    _logs.erase(chatId);
    std::error_code ec;
    fs::remove(logPath(chatId), ec);

    saveChats();
    if (serverId != noServer)
        saveServers();
    saveUsers();
    return chat;
}

JoinResult Store::joinServer(int userId, std::string_view invite)
{
    std::lock_guard lock(_mutex);
    auto it = std::find_if(_servers.begin(), _servers.end(), [&](const auto& s) { return s.second.invite == invite; });
    if (invite.empty() || it == _servers.end())
        throw Error(Status::NotFound, "invalid invite");

    ServerInfo& target = it->second;
    if (contains(target.members, userId))
        return { target, {} };

    std::vector<int> recipients = target.members;
    target.members.push_back(userId);
    for (int chatId : target.chats)
        addUnique(_chats[chatId].members, userId);

    saveServers();
    saveChats();
    saveUsers();
    return { target, std::move(recipients) };
}

ChatJoinResult Store::joinChat(int userId, int serverId, std::string_view invite)
{
    std::lock_guard lock(_mutex);
    auto it = std::find_if(_chats.begin(), _chats.end(), [&](const auto& c) { return c.second.invite == invite; });
    if (invite.empty() || it == _chats.end() || it->second.serverId != serverId)
        throw Error(Status::NotFound, "invalid invite");
    if (serverId != noServer && !contains(server(serverId).members, userId))
        throw Error(Status::Forbidden, "join the server first");

    Chat& chat = it->second;
    if (contains(chat.members, userId))
        return { chat, {} };

    std::vector<int> recipients = chat.members;
    chat.members.push_back(userId);
    saveChats();
    saveUsers();
    return { chat, std::move(recipients) };
}

} // namespace relay
