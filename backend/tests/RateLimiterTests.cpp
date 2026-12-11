#include "relay/security/RateLimiter.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace relay;
using namespace std::chrono_literals;

TEST_CASE("a token bucket allows bursts then refills")
{
    auto start = TokenBucket::Clock::now();
    TokenBucket bucket(3, 1, start);
    CHECK(bucket.take(start));
    CHECK(bucket.take(start));
    CHECK(bucket.take(start));
    CHECK_FALSE(bucket.take(start));
    CHECK(bucket.take(start + 1s));
    CHECK_FALSE(bucket.take(start + 1s));
}

TEST_CASE("the rate limiter keeps one bucket per key")
{
    auto start = TokenBucket::Clock::now();
    RateLimiter limiter(2, 0.1);
    CHECK(limiter.allow("a", start));
    CHECK(limiter.allow("a", start));
    CHECK_FALSE(limiter.allow("a", start));
    CHECK(limiter.allow("b", start));
    CHECK(limiter.allow("a", start + 10s));
}
