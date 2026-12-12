#pragma once

#include "relay/Log.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace relay {

/// Server settings, read from RELAY_* environment variables.
struct Config {
    std::string host = "0.0.0.0";
    std::uint16_t port = 8080;
    /// Folder of the server data; v1 JSON files found there are imported on first start.
    std::filesystem::path dataDir;
    /// SQLite database file (default: <dataDir>/relay.db).
    std::filesystem::path dbPath;
    /// Demo data imported into an empty database when dataDir has no v1 files.
    std::filesystem::path seedDir;
    /// Accepted values of the WebSocket Origin header. Empty means any origin.
    std::vector<std::string> allowedOrigins;
    unsigned threads = 0;
    /// Threads for the authentication requests, which hash passwords (slow and memory-hungry on purpose).
    unsigned authThreads = 2;
    /// Read the client address from X-Forwarded-For (only behind a trusted reverse proxy).
    bool trustProxy = false;
    /// Lifetime of an unused session token, in days.
    unsigned sessionTtlDays = 30;
    log::Level logLevel = log::Level::Info;

    static Config fromEnvironment();
};

} // namespace relay
