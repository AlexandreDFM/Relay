#include "TestData.hpp"
#include "relay/Protocol.hpp"
#include "relay/Store.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <functional>

using namespace relay;

namespace {
bool hasStatus(const std::function<void()>& action, Status status)
{
    try {
        action();
    } catch (const Error& error) {
        return error.status() == status;
    }
    return false;
}
} // namespace

TEST_CASE("the legacy seed loads with every relation")
{
    TestData data;
    Store store(data.path);

    CHECK(store.authenticate("Bob", "pass").id == 0);
    CHECK(hasStatus([&] { store.authenticate("Bob", "wrong"); }, Status::Unauthorized));

    auto servers = store.serversOf(0);
    CHECK(servers.size() == 3);
    for (const auto& server : servers) {
        CHECK(server.invite.size() == 12); // legacy guessable invites are replaced
        CHECK(server.owner >= 0);
    }

    auto chats = store.chatsOf(0);
    CHECK(chats.size() == 4);

    auto messages = store.messages(0, 0, 0, 50);
    REQUIRE(messages.size() == 2);
    CHECK(messages[0].createdAt == "2024-11-22T04:31:50");
}

TEST_CASE("new users can create servers and send messages")
{
    TestData data;
    Store store(data.path);

    User alice = store.registerUser("Alice", "secret");
    CHECK(hasStatus([&] { store.registerUser("alice", "other"); }, Status::Conflict));

    ServerInfo server = store.createServer(alice.id, "Alice's place");
    REQUIRE(server.chats.size() == 1);
    int general = server.chats.front();

    auto sent = store.addMessage(alice.id, server.id, general, "hello - with / separators");
    CHECK(sent.message.id == 0);
    CHECK(sent.recipients == std::vector<int> { alice.id });

    auto edited = store.editMessage(alice.id, server.id, general, sent.message.id, "edited");
    CHECK(edited.message.content == "edited");
    CHECK_FALSE(edited.message.editedAt.empty());
}

TEST_CASE("identifiers are never reused after a deletion")
{
    TestData data;
    int deletedId = 0;
    {
        Store store(data.path);
        Chat chat = store.createChat(0, noServer, "temporary");
        deletedId = chat.id;
        store.deleteChat(0, noServer, chat.id);
        Chat next = store.createChat(0, noServer, "next");
        CHECK(next.id == deletedId + 1);
    }
    Store reloaded(data.path);
    CHECK(reloaded.createChat(0, noServer, "after reload").id == deletedId + 2);
}

TEST_CASE("access rules are enforced")
{
    TestData data;
    Store store(data.path);

    // Jack (3) is in no chat.
    CHECK(hasStatus([&] { store.addMessage(3, noServer, 1, "intrusion"); }, Status::Forbidden));
    // Chat 0 belongs to server 0, not to the private space.
    CHECK(hasStatus([&] { store.messages(0, noServer, 0, 10); }, Status::NotFound));
    // Only the author can edit.
    auto sent = store.addMessage(0, 0, 0, "mine");
    CHECK(hasStatus([&] { store.editMessage(1, 0, 0, sent.message.id, "hacked"); }, Status::Forbidden));
    // Only the owner can delete a server.
    auto server = store.serversOf(0).front();
    int notOwner = server.owner == 0 ? 1 : 0;
    CHECK(hasStatus([&] { store.deleteServer(notOwner, server.id); }, Status::Forbidden));
}

TEST_CASE("joining a server gives access to its chats")
{
    TestData data;
    Store store(data.path);

    ServerInfo server = store.createServer(0, "Open server");
    int general = server.chats.front();
    CHECK(hasStatus([&] { store.messages(3, server.id, general, 10); }, Status::Forbidden));

    auto join = store.joinServer(3, server.invite);
    CHECK(join.recipients == std::vector<int> { 0 });
    CHECK(store.messages(3, server.id, general, 10).empty());

    // Joining twice is harmless.
    CHECK(store.joinServer(3, server.invite).recipients.empty());
    CHECK(hasStatus([&] { store.joinServer(3, "invite 0"); }, Status::NotFound));
}

TEST_CASE("deleting a server removes its chats")
{
    TestData data;
    Store store(data.path);

    ServerInfo server = store.createServer(1, "Short lived");
    int general = server.chats.front();
    auto members = store.deleteServer(1, server.id);
    CHECK(members == std::vector<int> { 1 });

    auto chats = store.chatsOf(1);
    CHECK(std::none_of(chats.begin(), chats.end(), [&](const Chat& chat) { return chat.id == general; }));
    CHECK_FALSE(std::filesystem::exists(data.path / "Chats" / (std::to_string(general) + ".json")));
}
