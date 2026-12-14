#include "relay/Config.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <stdexcept>
#include <string_view>
#include <thread>

#ifndef RELAY_DEFAULT_DATA_DIR
#define RELAY_DEFAULT_DATA_DIR "Database"
#endif

#ifndef RELAY_DEFAULT_SEED_DIR
#define RELAY_DEFAULT_SEED_DIR "seed"
#endif

namespace relay {

namespace {
    std::string env(const char* name, const std::string& fallback = {})
    {
        const char* value = std::getenv(name);
        return (value && *value) ? std::string(value) : fallback;
    }

    unsigned long parseNumber(const std::string& text, const char* name, unsigned long max)
    {
        if (text.empty() || !std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isdigit(c); }))
            throw std::invalid_argument(std::string(name) + " must be a number");
        unsigned long value = std::stoul(text);
        if (value > max)
            throw std::invalid_argument(std::string(name) + " is out of range");
        return value;
    }

    std::vector<std::string> splitList(std::string_view text)
    {
        std::vector<std::string> items;
        while (!text.empty()) {
            auto comma = text.find(',');
            auto item = text.substr(0, comma);
            while (!item.empty() && item.front() == ' ')
                item.remove_prefix(1);
            while (!item.empty() && item.back() == ' ')
                item.remove_suffix(1);
            if (!item.empty())
                items.emplace_back(item);
            if (comma == std::string_view::npos)
                break;
            text.remove_prefix(comma + 1);
        }
        return items;
    }
} // namespace

Config Config::fromEnvironment()
{
    Config config;

    config.host = env("RELAY_HOST", config.host);
    config.port = static_cast<std::uint16_t>(parseNumber(env("RELAY_PORT", "8080"), "RELAY_PORT", 65535));
    config.dataDir = env("RELAY_DATA_DIR", RELAY_DEFAULT_DATA_DIR);
    config.dbPath = env("RELAY_DB_PATH", (config.dataDir / "relay.db").string());
    config.seedDir = env("RELAY_SEED_DIR", RELAY_DEFAULT_SEED_DIR);
    const std::string trustProxy = env("RELAY_TRUST_PROXY", "0");
    config.trustProxy = trustProxy == "1" || trustProxy == "true";
    config.sessionTtlDays
        = static_cast<unsigned>(parseNumber(env("RELAY_SESSION_TTL_DAYS", "30"), "RELAY_SESSION_TTL_DAYS", 3650));
    if (config.sessionTtlDays == 0)
        config.sessionTtlDays = 1;
    config.allowedOrigins = splitList(env("RELAY_ALLOWED_ORIGINS"));
    config.logLevel = log::parseLevel(env("RELAY_LOG_LEVEL", "info"));

    auto threads = env("RELAY_THREADS");
    config.threads = threads.empty() ? std::max(1u, std::thread::hardware_concurrency())
                                     : static_cast<unsigned>(parseNumber(threads, "RELAY_THREADS", 256));
    if (config.threads == 0)
        config.threads = 1;
    config.authThreads
        = std::max(1u, static_cast<unsigned>(parseNumber(env("RELAY_AUTH_THREADS", "2"), "RELAY_AUTH_THREADS", 64)));

    return config;
}

} // namespace relay
