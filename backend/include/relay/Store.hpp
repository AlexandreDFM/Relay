#pragma once

#include <boost/json.hpp>
#include <cstddef>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace relay {

inline constexpr int noServer = -1;

struct User {
    int id = 0;
    std::string name;
    std::string password;
};

struct ServerInfo {
    int id = 0;
    std::string name;
    std::string invite;
    int owner = -1;
    std::vector<int> members;
    std::vector<int> chats;
};

struct Chat {
    int id = 0;
    std::string name;
    std::string invite;
    int owner = -1;
    std::vector<int> members;
    int serverId = noServer; ///< noServer for private chats
};

struct Message {
    int id = 0;
    int chatId = 0;
    int authorId = 0;
    std::string content;
    std::string createdAt;
    std::string editedAt; ///< empty when never edited
};

struct MessageResult {
    Message message;
    int serverId = noServer;
    std::vector<int> recipients;
};

struct JoinResult {
    ServerInfo server;
    std::vector<int> recipients; ///< members before the join
};

struct ChatJoinResult {
    Chat chat;
    std::vector<int> recipients; ///< members before the join
};

boost::json::object toJson(const User& user, bool online);
boost::json::object toJson(const ServerInfo& server);
boost::json::object toJson(const Chat& chat);
boost::json::object toJson(const Message& message);

/// Thread-safe data store persisted as JSON files in a data directory:
///   User.json, Servers.json, Chats.json and Chats/<chatId>.json
///
/// Every public method locks the store; writes go to a temporary file then are renamed,
/// so a crash never leaves a half-written file.
class Store {
public:
    /// Copies seedDir into dataDir when dataDir has no User.json yet.
    static void seedIfEmpty(const std::filesystem::path& dataDir, const std::filesystem::path& seedDir);

    explicit Store(std::filesystem::path dataDir);

    User authenticate(std::string_view name, std::string_view password) const;
    User registerUser(const std::string& name, const std::string& password);
    std::vector<User> users() const;

    std::vector<ServerInfo> serversOf(int userId) const;
    std::vector<Chat> chatsOf(int userId) const;

    std::vector<Message> messages(int userId, int serverId, int chatId, std::size_t limit);
    MessageResult addMessage(int userId, int serverId, int chatId, const std::string& content);
    MessageResult editMessage(int userId, int serverId, int chatId, int messageId, const std::string& content);

    ServerInfo createServer(int userId, const std::string& name);
    /// Creates a chat; also returns the members to notify.
    Chat createChat(int userId, int serverId, const std::string& name);

    /// Deletes a server (owner only) with its chats. Returns the former members.
    std::vector<int> deleteServer(int userId, int serverId);
    /// Deletes a chat (server owner, or chat owner for private chats). Returns the deleted chat.
    Chat deleteChat(int userId, int serverId, int chatId);

    JoinResult joinServer(int userId, std::string_view invite);
    ChatJoinResult joinChat(int userId, int serverId, std::string_view invite);

private:
    struct ChatLog {
        bool loaded = false;
        int nextId = 0;
        std::vector<Message> messages;
    };

    void load();
    void saveUsers() const;
    void saveServers() const;
    void saveChats() const;
    void saveLog(int chatId, const ChatLog& log) const;
    ChatLog& log(int chatId);

    ServerInfo& server(int serverId);
    Chat& accessibleChat(int userId, int serverId, int chatId);
    std::string uniqueInvite() const;
    std::filesystem::path logPath(int chatId) const;

    std::filesystem::path _dataDir;
    mutable std::mutex _mutex;

    std::map<int, User> _users;
    std::map<int, ServerInfo> _servers;
    std::map<int, Chat> _chats;
    std::map<int, ChatLog> _logs;

    int _nextUserId = 0;
    int _nextServerId = 0;
    int _nextChatId = 0;
};

/// Current UTC time as ISO 8601 ("2026-12-10T14:41:00Z").
std::string nowIso8601();

/// Random URL-safe token made of [A-Za-z0-9].
std::string randomToken(std::size_t length);

} // namespace relay
