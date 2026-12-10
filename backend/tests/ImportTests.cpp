#include "TestSupport.hpp"
#include "relay/db/LegacyImport.hpp"
#include "relay/services/AuthService.hpp"
#include "relay/services/ChatService.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>

using namespace relay;

TEST_CASE("the v1 demo seed is imported with every relation")
{
    TestDatabase data;
    auto summary = db::importOnFirstStart(data.db, "/nonexistent", RELAY_SEED_DIR, testPasswordParams);
    REQUIRE(summary.has_value());
    const auto imported = summary.value_or(db::ImportSummary {});
    CHECK(imported.users == 4);
    CHECK(imported.servers == 3);
    CHECK(imported.channels == 5);
    CHECK(imported.messages == 16);
    CHECK(imported.skipped == 0);

    // Plain-text passwords became Argon2id hashes and still work; user ids are kept.
    AuthService auth(data.db, testPasswordParams);
    CHECK(auth.login("Bob", "pass", std::nullopt).user.id == 0);
    auto lock = data.db.lock();
    auto hashes = data.db.prepare("SELECT COUNT(*) FROM users WHERE password_hash NOT LIKE '$argon2id$%'");
    hashes.step();
    CHECK(hashes.integer(0) == 0);
    lock.unlock();

    ChatService chat(data.db);
    // Bob is in server 1 only through his legacy list_serv entry: memberships are merged.
    CHECK(chat.serversOf(0).size() == 3);
    auto channels = chat.channelsOf(0);
    CHECK(channels.size() == 4);
    auto dms
        = std::count_if(channels.begin(), channels.end(), [](const Channel& c) { return c.kind == ChannelKind::Dm; });
    CHECK(dms == 2);

    CHECK(chat.serversOf(2).size() == 2);

    auto history = chat.messages(0, 1, std::nullopt, 100);
    CHECK(history.messages.size() == 14);
    CHECK(history.messages.front().content == "hello");
    CHECK(history.messages.front().createdAt.find('T') != std::string::npos);
}

TEST_CASE("the import runs only on an empty database")
{
    TestDatabase data;
    CHECK(db::importOnFirstStart(data.db, "/nonexistent", RELAY_SEED_DIR, testPasswordParams).has_value());
    CHECK_FALSE(db::importOnFirstStart(data.db, "/nonexistent", RELAY_SEED_DIR, testPasswordParams).has_value());
}

TEST_CASE("migrations are idempotent")
{
    TestDatabase data;
    CHECK(db::migrate(data.db) == db::migrations().back().version);
}
