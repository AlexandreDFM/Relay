#include "relay/db/LegacyImport.hpp"

#include "relay/Log.hpp"
#include "relay/Model.hpp"
#include "relay/db/Database.hpp"

#include <algorithm>
#include <boost/json.hpp>
#include <cctype>
#include <charconv>
#include <format>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace json = boost::json;
namespace fs = std::filesystem;

namespace relay::db {

namespace {
    // ---- Tolerant JSON readers: v1 files stored numbers as strings and empty lists as "". ----

    std::optional<Id> readId(const json::value& value)
    {
        if (value.is_int64() && value.get_int64() >= 0)
            return value.get_int64();
        if (value.is_uint64())
            return static_cast<Id>(value.get_uint64());
        if (value.is_string()) {
            std::string_view text = value.get_string();
            Id result = 0;
            auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), result);
            if (!text.empty() && ec == std::errc() && ptr == text.data() + text.size() && result >= 0)
                return result;
        }
        return std::nullopt;
    }

    std::optional<Id> readId(const json::object& object, std::string_view key)
    {
        const json::value* value = object.if_contains(key);
        return value != nullptr ? readId(*value) : std::nullopt;
    }

    std::string readString(const json::object& object, std::string_view key)
    {
        const json::value* value = object.if_contains(key);
        return (value != nullptr && value->is_string()) ? std::string(value->get_string()) : std::string();
    }

    std::vector<Id> readIdList(const json::object& object, std::string_view key)
    {
        std::vector<Id> result;
        const json::value* value = object.if_contains(key);
        if (value == nullptr || !value->is_array())
            return result;
        for (const auto& item : value->get_array())
            if (auto id = readId(item); id && std::find(result.begin(), result.end(), *id) == result.end())
                result.push_back(*id);
        return result;
    }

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

    std::vector<json::object> readObjects(const json::value& root, std::string_view key)
    {
        std::vector<json::object> objects;
        if (!root.is_object())
            return objects;
        const json::value* value = root.get_object().if_contains(key);
        if (value == nullptr || !value->is_array())
            return objects;
        for (const auto& item : value->get_array())
            if (item.is_object())
                objects.push_back(item.get_object());
        return objects;
    }

    /// v1 dates were "YYYY-MM-DD HH:MM:SS" in the server's local time: keep them without a zone.
    std::string normalizeTime(std::string time)
    {
        if (time.size() == 19 && time[10] == ' ')
            time[10] = 'T';
        return time.empty() ? nowIso8601() : time;
    }

    std::string lowercase(std::string text)
    {
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
        return text;
    }

    void addUnique(std::vector<Id>& ids, Id id)
    {
        if (std::find(ids.begin(), ids.end(), id) == ids.end())
            ids.push_back(id);
    }

    struct LegacyUser {
        Id id = 0;
        std::string name;
        std::string passwordHash;
    };

    struct LegacyServer {
        Id id = 0;
        std::string name;
        std::optional<Id> owner;
        std::vector<Id> members;
        std::vector<Id> chats;
    };

    struct LegacyChat {
        Id id = 0;
        std::string name;
        std::vector<Id> members;
    };

    /// Content of a v1 data folder, with memberships merged and dangling references removed.
    struct LegacyData {
        std::vector<LegacyUser> users;
        std::map<Id, LegacyServer> servers;
        std::map<Id, LegacyChat> chats;

        bool hasUser(Id id) const
        {
            return std::any_of(users.begin(), users.end(), [&](const auto& user) { return user.id == id; });
        }
    };

    LegacyData readLegacy(const fs::path& folder, const crypto::PasswordParams& params, ImportSummary& summary)
    {
        LegacyData data;
        std::map<Id, std::vector<Id>> userServers;
        std::map<Id, std::vector<Id>> userChats;
        std::set<std::string> takenNames;

        for (const auto& object : readObjects(readJsonFile(folder / "User.json"), "users")) {
            auto id = readId(object, "id");
            std::string name = readString(object, "name");
            if (!id || name.empty() || data.hasUser(*id) || !takenNames.insert(lowercase(name)).second) {
                ++summary.skipped;
                continue;
            }
            data.users.push_back(
                { *id, std::move(name), crypto::hashPassword(readString(object, "password"), params) });
            userServers[*id] = readIdList(object, "list_serv");
            userChats[*id] = readIdList(object, "list_chats");
        }

        for (const auto& object : readObjects(readJsonFile(folder / "Servers.json"), "servers"))
            if (auto id = readId(object, "id"))
                data.servers[*id] = { *id, readString(object, "name"), readId(object, "owner"),
                    readIdList(object, "aut_user"), readIdList(object, "chats") };

        for (const auto& object : readObjects(readJsonFile(folder / "Chats.json"), "chats"))
            if (auto id = readId(object, "id"))
                data.chats[*id] = { *id, readString(object, "name"), readIdList(object, "aut_user") };

        // Older files duplicated memberships in User.json: merge them.
        for (const auto& [userId, ids] : userServers)
            for (Id serverId : ids)
                if (auto it = data.servers.find(serverId); it != data.servers.end())
                    addUnique(it->second.members, userId);
        for (const auto& [userId, ids] : userChats)
            for (Id chatId : ids)
                if (auto it = data.chats.find(chatId); it != data.chats.end())
                    addUnique(it->second.members, userId);

        auto unknown = [&](Id userId) { return !data.hasUser(userId); };
        for (auto& [id, server] : data.servers)
            std::erase_if(server.members, unknown);
        for (auto& [id, chat] : data.chats)
            std::erase_if(chat.members, unknown);
        return data;
    }

    void writeUsers(Database& db, const LegacyData& data, const std::string& now, ImportSummary& summary)
    {
        auto insert = db.prepare("INSERT INTO users (id, name, password_hash, created_at) VALUES (?1, ?2, ?3, ?4)");
        for (const auto& user : data.users) {
            insert.reset();
            insert.bind(1, user.id)
                .bind(2, std::string_view(user.name))
                .bind(3, std::string_view(user.passwordHash))
                .bind(4, std::string_view(now));
            insert.run();
            ++summary.users;
        }
    }

    Id ownerOf(const LegacyServer& server)
    {
        const bool valid = server.owner
            && std::find(server.members.begin(), server.members.end(), *server.owner) != server.members.end();
        return valid ? *server.owner : server.members.front();
    }

    /// Writes the servers and their chats (as text channels). Returns the ids of the chats used.
    std::set<Id> writeServers(Database& db, const LegacyData& data, const std::string& now, ImportSummary& summary)
    {
        auto insertServer = db.prepare("INSERT INTO servers (id, name, owner_id, created_at) VALUES (?1, ?2, ?3, ?4)");
        auto insertMember
            = db.prepare("INSERT INTO server_members (server_id, user_id, role, joined_at) VALUES (?1, ?2, ?3, ?4)");
        auto insertChannel = db.prepare("INSERT INTO channels (id, server_id, kind, name, position, created_at) "
                                        "VALUES (?1, ?2, 'text', ?3, ?4, ?5)");
        std::set<Id> used;

        for (const auto& [id, server] : data.servers) {
            if (server.members.empty()) {
                ++summary.skipped;
                continue;
            }
            const Id owner = ownerOf(server);
            insertServer.reset();
            insertServer.bind(1, id)
                .bind(2, std::string_view(server.name.empty() ? std::string("Server") : server.name))
                .bind(3, owner)
                .bind(4, std::string_view(now));
            insertServer.run();
            ++summary.servers;

            for (Id userId : server.members) {
                insertMember.reset();
                insertMember.bind(1, id)
                    .bind(2, userId)
                    .bind(3, std::string_view(userId == owner ? "owner" : "member"))
                    .bind(4, std::string_view(now));
                insertMember.run();
            }

            std::int64_t position = 0;
            for (Id chatId : server.chats) {
                auto chat = data.chats.find(chatId);
                if (chat == data.chats.end() || !used.insert(chatId).second)
                    continue;
                insertChannel.reset();
                insertChannel.bind(1, chatId)
                    .bind(2, id)
                    .bind(3, std::string_view(chat->second.name.empty() ? std::string("general") : chat->second.name))
                    .bind(4, position++)
                    .bind(5, std::string_view(now));
                insertChannel.run();
                ++summary.channels;
            }
        }
        return used;
    }

    /// Chats outside any server become direct-message channels. Adds their ids to `used`.
    void writeDirectMessages(
        Database& db, const LegacyData& data, std::set<Id>& used, const std::string& now, ImportSummary& summary)
    {
        auto insertChannel = db.prepare("INSERT INTO channels (id, server_id, kind, name, position, created_at) "
                                        "VALUES (?1, NULL, 'dm', ?2, 0, ?3)");
        auto insertMember = db.prepare("INSERT INTO channel_members (channel_id, user_id) VALUES (?1, ?2)");

        for (const auto& [id, chat] : data.chats) {
            if (used.contains(id))
                continue;
            if (chat.members.empty()) {
                ++summary.skipped;
                continue;
            }
            insertChannel.reset();
            insertChannel.bind(1, id)
                .bind(2, std::string_view(chat.name == "private" ? std::string() : chat.name))
                .bind(3, std::string_view(now));
            insertChannel.run();
            for (Id userId : chat.members) {
                insertMember.reset();
                insertMember.bind(1, id).bind(2, userId);
                insertMember.run();
            }
            used.insert(id);
            ++summary.channels;
        }
    }

    void writeMessages(
        Database& db, const LegacyData& data, const fs::path& folder, const std::set<Id>& chats, ImportSummary& summary)
    {
        auto insert = db.prepare("INSERT INTO messages (channel_id, author_id, content, created_at, edited_at) "
                                 "VALUES (?1, ?2, ?3, ?4, ?5)");
        for (Id chatId : chats) {
            auto messages = readObjects(readJsonFile(folder / "Chats" / std::format("{}.json", chatId)), "messages");
            std::stable_sort(messages.begin(), messages.end(),
                [](const auto& a, const auto& b) { return readId(a, "id").value_or(0) < readId(b, "id").value_or(0); });
            for (const auto& object : messages) {
                auto author = readId(object, "aut");
                std::string content = readString(object, "data");
                if (!author || !data.hasUser(*author) || content.empty()) {
                    ++summary.skipped;
                    continue;
                }
                std::string edited = readString(object, "edited");
                insert.reset();
                insert.bind(1, chatId)
                    .bind(2, *author)
                    .bind(3, std::string_view(content))
                    .bind(4, std::string_view(normalizeTime(readString(object, "time"))))
                    .bind(5, edited.empty() ? std::optional<std::string>() : normalizeTime(edited));
                insert.run();
                ++summary.messages;
            }
        }
    }
} // namespace

ImportSummary importLegacyData(Database& db, const fs::path& folder, const crypto::PasswordParams& params)
{
    ImportSummary summary;
    const std::string now = nowIso8601();
    // Read (and hash the passwords) before taking the database lock.
    const LegacyData data = readLegacy(folder, params, summary);

    auto lock = db.lock();
    db.transaction([&] {
        writeUsers(db, data, now, summary);
        std::set<Id> chats = writeServers(db, data, now, summary);
        writeDirectMessages(db, data, chats, now, summary);
        writeMessages(db, data, folder, chats, summary);
    });
    return summary;
}

std::optional<ImportSummary> importOnFirstStart(
    Database& db, const fs::path& legacyFolder, const fs::path& seedFolder, const crypto::PasswordParams& params)
{
    {
        auto lock = db.lock();
        auto count = db.prepare("SELECT COUNT(*) FROM users");
        count.step();
        if (count.integer(0) > 0)
            return std::nullopt;
    }

    fs::path source;
    if (fs::exists(legacyFolder / "User.json"))
        source = legacyFolder;
    else if (fs::exists(seedFolder / "User.json"))
        source = seedFolder;
    else {
        log::warn("no legacy data nor seed found: starting with an empty database");
        return std::nullopt;
    }

    ImportSummary summary = importLegacyData(db, source, params);
    log::info("imported {} user(s), {} server(s), {} channel(s), {} message(s) from {} ({} record(s) skipped)",
        summary.users, summary.servers, summary.channels, summary.messages, source.string(), summary.skipped);
    return summary;
}

} // namespace relay::db
