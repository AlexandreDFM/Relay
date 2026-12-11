#include "TestSupport.hpp"
#include "relay/services/AuthService.hpp"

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
