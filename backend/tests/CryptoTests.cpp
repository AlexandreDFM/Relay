#include "TestSupport.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cctype>
#include <set>

using namespace relay;

TEST_CASE("passwords are hashed with Argon2id and a random salt")
{
    auto first = crypto::hashPassword("correct horse", testPasswordParams);
    auto second = crypto::hashPassword("correct horse", testPasswordParams);
    CHECK(first.starts_with("$argon2id$"));
    CHECK(first != second);
    CHECK(crypto::verifyPassword(first, "correct horse"));
    CHECK_FALSE(crypto::verifyPassword(first, "wrong"));
    CHECK_FALSE(crypto::verifyPassword("pass", "pass")); // a plain-text value is never accepted
}

TEST_CASE("session tokens are long, random and stored hashed")
{
    std::set<std::string> tokens;
    for (int i = 0; i < 100; ++i)
        tokens.insert(crypto::newSessionToken());
    CHECK(tokens.size() == 100);
    const auto& token = *tokens.begin();
    CHECK(token.size() == 43);
    CHECK(std::all_of(
        token.begin(), token.end(), [](unsigned char c) { return std::isalnum(c) || c == '-' || c == '_'; }));

    CHECK(crypto::hashToken(token) == crypto::hashToken(token));
    CHECK(crypto::hashToken(token).size() == 64);
    CHECK(crypto::hashToken(token) != crypto::hashToken(token + "x"));
}

TEST_CASE("random codes are alphanumeric")
{
    auto code = crypto::randomAlphanumeric(500);
    CHECK(code.size() == 500);
    CHECK(std::all_of(code.begin(), code.end(), [](unsigned char c) { return std::isalnum(c); }));
}
