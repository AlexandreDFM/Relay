#include "TestSupport.hpp"
#include "relay/services/AuthService.hpp"
#include "relay/services/ChatService.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>

using namespace relay;

TEST_CASE("register, log in, resume and log out")
{
    TestDatabase data;
    AuthService auth(data.db, testPasswordParams);

    User alice = auth.registerUser("Alice", "long password");
    CHECK(alice.name == "Alice");
    CHECK(throwsCode([&] { auth.registerUser("alice", "another one"); }, ErrorCode::Conflict));

    auto login = auth.login("Alice", "long password", "laptop");
    CHECK(login.user.id == alice.id);
    CHECK(login.tokenHash == crypto::hashToken(login.token));

    // Only the hash of the token is stored.
    auto lock = data.db.lock();
    auto stored = data.db.prepare("SELECT token_hash, device FROM sessions");
    REQUIRE(stored.step());
    CHECK(stored.text(0) == login.tokenHash);
    CHECK(stored.text(1) == "laptop");
    lock.unlock();

    auto resumed = auth.resume(login.token);
    CHECK(resumed.user.id == alice.id);
    CHECK(resumed.tokenHash == login.tokenHash);

    auth.logout(login.tokenHash);
    CHECK(throwsCode([&] { auth.resume(login.token); }, ErrorCode::Unauthorized));
}

TEST_CASE("wrong credentials are refused the same way")
{
    TestDatabase data;
    AuthService auth(data.db, testPasswordParams);
    auth.registerUser("Alice", "long password");

    CHECK(throwsCode([&] { auth.login("Alice", "wrong password", std::nullopt); }, ErrorCode::Unauthorized));
    CHECK(throwsCode([&] { auth.login("Nobody", "long password", std::nullopt); }, ErrorCode::Unauthorized));
    CHECK(throwsCode([&] { auth.resume("not a token"); }, ErrorCode::Unauthorized));
}

TEST_CASE("expired sessions cannot be resumed")
{
    TestDatabase data;
    AuthService auth(data.db, testPasswordParams, std::chrono::seconds(-1));
    auth.registerUser("Alice", "long password");
    auto login = auth.login("Alice", "long password", std::nullopt);
    CHECK(throwsCode([&] { auth.resume(login.token); }, ErrorCode::Unauthorized));
}

TEST_CASE("users are listed by id")
{
    TestDatabase data;
    AuthService auth(data.db, testPasswordParams);
    auth.registerUser("Alice", "long password");
    auth.registerUser("Bob", "long password");
    auto users = auth.users();
    REQUIRE(users.size() == 2);
    CHECK(users[0].name == "Alice");
    auto bob = auth.user(users[1].id);
    REQUIRE(bob.has_value());
    CHECK(bob.value_or(User {}).name == "Bob");
    CHECK_FALSE(auth.user(999).has_value());
}

TEST_CASE("changing the password revokes the other sessions")
{
    TestDatabase data;
    AuthService auth(data.db, testPasswordParams);
    Id alice = auth.registerUser("Alice", "long password").id;
    auto phone = auth.login("Alice", "long password", "phone");
    auto laptop = auth.login("Alice", "long password", "laptop");

    CHECK(throwsCode([&] { auth.changePassword(alice, phone.tokenHash, "wrong password", "new password"); },
        ErrorCode::Unauthorized));

    auto revoked = auth.changePassword(alice, phone.tokenHash, "long password", "new password");
    CHECK(revoked == std::vector<std::string> { laptop.tokenHash });
    CHECK(auth.resume(phone.token).user.id == alice);
    CHECK(throwsCode([&] { auth.resume(laptop.token); }, ErrorCode::Unauthorized));
    CHECK(throwsCode([&] { auth.login("Alice", "long password", std::nullopt); }, ErrorCode::Unauthorized));
    CHECK(auth.login("Alice", "new password", std::nullopt).user.id == alice);
}

TEST_CASE("sessions are listed and revoked by their public id")
{
    TestDatabase data;
    AuthService auth(data.db, testPasswordParams);
    Id alice = auth.registerUser("Alice", "long password").id;
    Id bob = auth.registerUser("Bob", "long password").id;
    auto phone = auth.login("Alice", "long password", "phone");
    auth.login("Alice", "long password", "laptop");

    auto sessions = auth.sessions(alice);
    REQUIRE(sessions.size() == 2);
    auto phoneSession
        = std::find_if(sessions.begin(), sessions.end(), [](const auto& s) { return s.device == "phone"; });
    REQUIRE(phoneSession != sessions.end());
    CHECK(phoneSession->id == phone.tokenHash.substr(0, phoneSession->id.size()));

    // Someone else's session id is unknown to Bob.
    CHECK(throwsCode([&] { auth.revokeSession(bob, phoneSession->id); }, ErrorCode::NotFound));
    CHECK(auth.revokeSession(alice, phoneSession->id) == phone.tokenHash);
    CHECK(throwsCode([&] { auth.resume(phone.token); }, ErrorCode::Unauthorized));
    CHECK(auth.sessions(alice).size() == 1);
    CHECK(throwsCode([&] { auth.revokeSession(alice, "short"); }, ErrorCode::NotFound));
}

TEST_CASE("a deleted account cannot log in and frees its name")
{
    TestDatabase data;
    AuthService auth(data.db, testPasswordParams);
    ChatService chat(data.db);
    Id owner = auth.registerUser("Owner", "long password").id;
    Id alice = auth.registerUser("Alice", "long password").id;
    auto created = chat.createServer(owner, "Server");
    chat.acceptInvite(alice, chat.createInvite(owner, created.server.id, std::nullopt, std::nullopt).code);
    auto message = chat.sendMessage(alice, created.general.id, "hello").message;
    auto login = auth.login("Alice", "long password", std::nullopt);

    CHECK(throwsCode([&] { auth.deleteAccount(alice, "wrong password"); }, ErrorCode::Unauthorized));
    // An owner must delete their servers first.
    CHECK(throwsCode([&] { auth.deleteAccount(owner, "long password"); }, ErrorCode::Conflict));

    CHECK(auth.deleteAccount(alice, "long password") == std::vector<std::string> { login.tokenHash });
    CHECK(throwsCode([&] { auth.resume(login.token); }, ErrorCode::Unauthorized));
    CHECK(throwsCode([&] { auth.login("Alice", "long password", std::nullopt); }, ErrorCode::Unauthorized));
    CHECK_FALSE(auth.user(alice));
    CHECK(auth.users().size() == 1);

    // Gone from the server; the message stays, with its author id.
    CHECK(chat.serversOf(alice).empty());
    auto history = chat.messages(owner, created.general.id, std::nullopt, 50).messages;
    REQUIRE(history.size() == 1);
    CHECK(history[0].id == message.id);
    CHECK(history[0].authorId == alice);

    CHECK(auth.registerUser("Alice", "long password").id != alice);
}

TEST_CASE("the profile changes field by field")
{
    TestDatabase data;
    AuthService auth(data.db, testPasswordParams);
    Id alice = auth.registerUser("Alice", "long password").id;

    ProfileChange named;
    named.displayName = "Alice L.";
    named.statusText = "Away";
    User user = auth.updateProfile(alice, named);
    CHECK(user.displayName == "Alice L.");
    CHECK(user.statusText == "Away");
    CHECK_FALSE(user.avatar.has_value());

    // An absent field stays, an empty one is removed; the profile is read back everywhere.
    ProfileChange pictured;
    pictured.avatar = "data:image/png;base64,iVBORw0K";
    pictured.statusText = std::optional<std::string> {};
    auth.updateProfile(alice, pictured);
    User stored = auth.user(alice).value_or(User {});
    CHECK(stored.displayName == "Alice L.");
    CHECK(stored.avatar == "data:image/png;base64,iVBORw0K");
    CHECK_FALSE(stored.statusText.has_value());
    CHECK(auth.login("Alice", "long password", std::nullopt).user.displayName == "Alice L.");
    CHECK(auth.users().front().avatar == stored.avatar);

    CHECK(throwsCode([&] { auth.updateProfile(alice + 1, {}); }, ErrorCode::NotFound));
}
