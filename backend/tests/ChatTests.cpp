#include "TestSupport.hpp"
#include "relay/services/AuthService.hpp"
#include "relay/services/ChatService.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>

using namespace relay;

namespace {
struct World {
    TestDatabase data;
    AuthService auth { data.db, testPasswordParams };
    ChatService chat { data.db };
    Id owner = auth.registerUser("Owner", "long password").id;
    Id member = auth.registerUser("Member", "long password").id;
    Id outsider = auth.registerUser("Outsider", "long password").id;

    /// A server with the owner and the member, and its general channel.
    std::pair<Id, Id> server()
    {
        auto created = chat.createServer(owner, "Server");
        auto invite = chat.createInvite(owner, created.server.id, std::nullopt, std::nullopt);
        chat.acceptInvite(member, invite.code);
        return { created.server.id, created.general.id };
    }
};

bool has(const std::vector<Id>& ids, Id id)
{
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}
} // namespace

TEST_CASE("a new server has its owner and a general channel")
{
    World world;
    auto created = world.chat.createServer(world.owner, "Server");
    CHECK(created.server.ownerId == world.owner);
    REQUIRE(created.server.members.size() == 1);
    CHECK(created.server.members[0].role == Role::Owner);
    CHECK(created.general.name == "general");
    CHECK(created.general.memberIds == std::vector<Id> { world.owner });
    CHECK(world.chat.serversOf(world.owner).size() == 1);
    CHECK(world.chat.serversOf(world.member).empty());
}

TEST_CASE("invites honour their limits")
{
    World world;
    auto created = world.chat.createServer(world.owner, "Server");
    auto single = world.chat.createInvite(world.owner, created.server.id, std::nullopt, 1);
    CHECK(single.code.size() >= 10);

    auto accepted = world.chat.acceptInvite(world.member, single.code);
    CHECK_FALSE(accepted.alreadyMember);
    CHECK(accepted.channels.size() == 1);
    CHECK(has(accepted.channels[0].memberIds, world.member));

    // Accepting again changes nothing and does not count as a use.
    CHECK(world.chat.acceptInvite(world.member, single.code).alreadyMember);
    CHECK(throwsCode([&] { world.chat.acceptInvite(world.outsider, single.code); }, ErrorCode::NotFound));

    auto expired = world.chat.createInvite(world.owner, created.server.id, -10, std::nullopt);
    CHECK(throwsCode([&] { world.chat.acceptInvite(world.outsider, expired.code); }, ErrorCode::NotFound));
    CHECK(throwsCode([&] { world.chat.acceptInvite(world.outsider, "nope"); }, ErrorCode::NotFound));
    CHECK(throwsCode([&] { world.chat.createInvite(world.outsider, created.server.id, std::nullopt, std::nullopt); },
        ErrorCode::NotFound));
}

TEST_CASE("only owners and admins manage channels")
{
    World world;
    auto [serverId, generalId] = world.server();
    CHECK(throwsCode([&] { world.chat.createChannel(world.member, serverId, "x"); }, ErrorCode::Forbidden));
    CHECK(throwsCode([&] { world.chat.createChannel(world.outsider, serverId, "x"); }, ErrorCode::NotFound));

    auto channel = world.chat.createChannel(world.owner, serverId, "random");
    CHECK(channel.position == 1);
    CHECK(has(channel.memberIds, world.member));

    CHECK(throwsCode([&] { world.chat.deleteChannel(world.member, channel.id); }, ErrorCode::Forbidden));
    CHECK(world.chat.deleteChannel(world.owner, channel.id).id == channel.id);
    CHECK(world.chat.channelsOf(world.member).size() == 1);
    (void)generalId;
}

TEST_CASE("messages: send, page, edit and delete")
{
    World world;
    auto [serverId, channelId] = world.server();

    std::vector<Id> ids;
    ids.reserve(5);
    for (int i = 0; i < 5; ++i)
        ids.push_back(world.chat.sendMessage(world.owner, channelId, "message " + std::to_string(i)).message.id);

    auto latest = world.chat.messages(world.member, channelId, std::nullopt, 2);
    REQUIRE(latest.messages.size() == 2);
    CHECK(latest.hasMore);
    CHECK(latest.messages[0].id == ids[3]);
    CHECK(latest.messages[1].id == ids[4]);

    auto older = world.chat.messages(world.member, channelId, latest.messages[0].id, 10);
    CHECK(older.messages.size() == 3);
    CHECK_FALSE(older.hasMore);

    CHECK(throwsCode([&] { world.chat.messages(world.outsider, channelId, std::nullopt, 10); }, ErrorCode::NotFound));
    CHECK(throwsCode([&] { world.chat.sendMessage(world.outsider, channelId, "hi"); }, ErrorCode::NotFound));

    auto edited = world.chat.editMessage(world.owner, ids[0], "edited");
    CHECK(edited.message.content == "edited");
    CHECK(edited.message.editedAt.has_value());
    CHECK(has(edited.recipients, world.member));
    CHECK(throwsCode([&] { world.chat.editMessage(world.member, ids[0], "x"); }, ErrorCode::Forbidden));

    // A member cannot delete someone else's message, the owner moderates.
    auto own = world.chat.sendMessage(world.member, channelId, "mine").message.id;
    CHECK(throwsCode([&] { world.chat.deleteMessage(world.member, ids[1]); }, ErrorCode::Forbidden));
    CHECK(world.chat.deleteMessage(world.member, own).messageId == own);
    CHECK(world.chat.deleteMessage(world.owner, ids[1]).channelId == channelId);
    CHECK(throwsCode([&] { world.chat.editMessage(world.owner, ids[1], "back"); }, ErrorCode::NotFound));
    CHECK(world.chat.messages(world.owner, channelId, std::nullopt, 100).messages.size() == 4);
    (void)serverId;
}

TEST_CASE("direct messages are private and reused")
{
    World world;
    auto opened = world.chat.openDm(world.owner, { world.member, world.member, world.owner });
    CHECK(opened.created);
    CHECK(opened.channel.kind == ChannelKind::Dm);
    CHECK(opened.channel.memberIds == std::vector<Id> { world.owner, world.member });

    auto again = world.chat.openDm(world.member, { world.owner });
    CHECK_FALSE(again.created);
    CHECK(again.channel.id == opened.channel.id);

    auto group = world.chat.openDm(world.owner, { world.member, world.outsider });
    CHECK(group.created);
    CHECK(group.channel.id != opened.channel.id);

    CHECK(throwsCode([&] { world.chat.openDm(world.owner, {}); }, ErrorCode::BadRequest));
    CHECK(throwsCode([&] { world.chat.openDm(world.owner, { 999 }); }, ErrorCode::NotFound));
    CHECK(throwsCode([&] { world.chat.sendMessage(world.outsider, opened.channel.id, "hi"); }, ErrorCode::NotFound));
    CHECK(throwsCode([&] { world.chat.deleteChannel(world.owner, opened.channel.id); }, ErrorCode::BadRequest));
    CHECK(world.chat.channelsOf(world.outsider).size() == 1);
}

TEST_CASE("deleting a server removes everything in it")
{
    World world;
    auto [serverId, channelId] = world.server();
    auto messageId = world.chat.sendMessage(world.member, channelId, "hello").message.id;

    CHECK(throwsCode([&] { world.chat.deleteServer(world.member, serverId); }, ErrorCode::Forbidden));
    CHECK(throwsCode([&] { world.chat.deleteServer(world.outsider, serverId); }, ErrorCode::NotFound));

    auto deleted = world.chat.deleteServer(world.owner, serverId);
    CHECK(deleted.formerMembers.size() == 2);
    CHECK(world.chat.serversOf(world.member).empty());
    CHECK(world.chat.channelsOf(world.member).empty());
    CHECK(throwsCode([&] { world.chat.editMessage(world.member, messageId, "x"); }, ErrorCode::NotFound));

    auto lock = world.data.db.lock();
    auto count = world.data.db.prepare("SELECT (SELECT COUNT(*) FROM messages) + (SELECT COUNT(*) FROM invites)");
    count.step();
    CHECK(count.integer(0) == 0);
}

TEST_CASE("ids are never reused")
{
    World world;
    auto first = world.chat.createServer(world.owner, "A").server.id;
    world.chat.deleteServer(world.owner, first);
    CHECK(world.chat.createServer(world.owner, "B").server.id > first);
}

TEST_CASE("members leave, are removed and get roles by rank")
{
    World world;
    // Plain variables: clang-analyzer loses track of structured bindings captured by the lambdas below.
    const auto created = world.server();
    const Id serverId = created.first;
    const Id channelId = created.second;
    Id third = world.auth.registerUser("Third", "long password").id;
    world.chat.acceptInvite(third, world.chat.createInvite(world.owner, serverId, std::nullopt, std::nullopt).code);

    // Only the owner gives roles, never the owner role, never to the owner.
    CHECK(throwsCode([&] { world.chat.setRole(world.member, serverId, third, Role::Admin); }, ErrorCode::Forbidden));
    CHECK(throwsCode([&] { world.chat.setRole(world.owner, serverId, third, Role::Owner); }, ErrorCode::BadRequest));
    CHECK(throwsCode(
        [&] { world.chat.setRole(world.owner, serverId, world.owner, Role::Member); }, ErrorCode::BadRequest));
    auto promoted = world.chat.setRole(world.owner, serverId, world.member, Role::Admin);
    CHECK(promoted.role == Role::Admin);
    CHECK(promoted.recipients.size() == 3);

    // An admin removes plain members only, and nobody removes the owner.
    CHECK(throwsCode([&] { world.chat.removeMember(world.member, serverId, world.owner); }, ErrorCode::Forbidden));
    CHECK(throwsCode([&] { world.chat.removeMember(world.outsider, serverId, third); }, ErrorCode::NotFound));
    auto removed = world.chat.removeMember(world.member, serverId, third);
    CHECK(removed.recipients.size() == 3);
    CHECK(world.chat.serversOf(third).empty());
    CHECK(throwsCode([&] { world.chat.sendMessage(third, channelId, "hi"); }, ErrorCode::NotFound));
    CHECK(throwsCode([&] { world.chat.removeMember(world.owner, serverId, third); }, ErrorCode::NotFound));

    // The owner cannot leave; others can.
    CHECK(throwsCode([&] { world.chat.leaveServer(world.owner, serverId); }, ErrorCode::BadRequest));
    world.chat.leaveServer(world.member, serverId);
    CHECK(world.chat.serversOf(world.member).empty());
    CHECK(world.chat.serversOf(world.owner).front().members.size() == 1);
}

TEST_CASE("a message sent again with the same client id is stored once")
{
    World world;
    auto [serverId, channelId] = world.server();
    auto other = world.chat.createChannel(world.owner, serverId, "other").id;

    auto first = world.chat.sendMessage(world.member, channelId, "hello", "c-1");
    CHECK_FALSE(first.duplicate);
    CHECK(first.message.clientId == "c-1");

    auto again = world.chat.sendMessage(world.member, channelId, "hello", "c-1");
    CHECK(again.duplicate);
    CHECK(again.message.id == first.message.id);
    CHECK(world.chat.messages(world.member, channelId, std::nullopt, 50).messages.size() == 1);

    // The id belongs to its author: someone else may use it, but not in another channel.
    CHECK_FALSE(world.chat.sendMessage(world.owner, channelId, "hi", "c-1").duplicate);
    CHECK(throwsCode([&] { world.chat.sendMessage(world.member, other, "hello", "c-1"); }, ErrorCode::BadRequest));
}
