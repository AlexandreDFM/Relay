#pragma once

#include <chrono>
#include <cstddef>
#include <mutex>
#include <string>
#include <unordered_map>

namespace relay {

/// Token bucket: each key may spend `capacity` tokens at once, refilled at `perSecond`.
class TokenBucket {
public:
    using Clock = std::chrono::steady_clock;

    TokenBucket(double capacity, double perSecond, Clock::time_point now = Clock::now());

    /// Spends one token if available.
    bool take(Clock::time_point now = Clock::now());

private:
    double _capacity;
    double _perSecond;
    double _tokens;
    Clock::time_point _updated;
};

/// Thread-safe token buckets by key (e.g. client IP address).
class RateLimiter {
public:
    RateLimiter(double capacity, double perSecond);

    bool allow(const std::string& key, TokenBucket::Clock::time_point now = TokenBucket::Clock::now());

private:
    struct Entry {
        TokenBucket bucket;
        TokenBucket::Clock::time_point lastUsed;
    };

    void prune(TokenBucket::Clock::time_point now);

    double _capacity;
    double _perSecond;
    std::mutex _mutex;
    std::unordered_map<std::string, Entry> _entries;
    TokenBucket::Clock::time_point _lastPrune;
};

} // namespace relay
