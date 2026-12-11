#include "relay/security/RateLimiter.hpp"

#include <algorithm>

namespace relay {

namespace {
    constexpr auto pruneInterval = std::chrono::minutes(5);
}

TokenBucket::TokenBucket(double capacity, double perSecond, Clock::time_point now)
    : _capacity(capacity)
    , _perSecond(perSecond)
    , _tokens(capacity)
    , _updated(now)
{
}

bool TokenBucket::take(Clock::time_point now)
{
    if (now > _updated) {
        const std::chrono::duration<double> elapsed = now - _updated;
        _tokens = std::min(_capacity, _tokens + (elapsed.count() * _perSecond));
        _updated = now;
    }
    if (_tokens < 1.0)
        return false;
    _tokens -= 1.0;
    return true;
}

RateLimiter::RateLimiter(double capacity, double perSecond)
    : _capacity(capacity)
    , _perSecond(perSecond)
    , _lastPrune(TokenBucket::Clock::now())
{
}

bool RateLimiter::allow(const std::string& key, TokenBucket::Clock::time_point now)
{
    std::lock_guard lock(_mutex);
    prune(now);
    auto it = _entries.try_emplace(key, Entry { TokenBucket(_capacity, _perSecond, now), now }).first;
    it->second.lastUsed = now;
    return it->second.bucket.take(now);
}

void RateLimiter::prune(TokenBucket::Clock::time_point now)
{
    if (now - _lastPrune < pruneInterval)
        return;
    _lastPrune = now;
    // An idle key has refilled its bucket: forgetting it changes nothing.
    const auto refillTime = std::chrono::duration<double>(_capacity / _perSecond);
    std::erase_if(_entries, [&](const auto& entry) { return now - entry.second.lastUsed > refillTime; });
}

} // namespace relay
