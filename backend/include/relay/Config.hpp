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
    std::filesystem::path dataDir;
    std::filesystem::path seedDir;
    /// Accepted values of the WebSocket Origin header. Empty means any origin.
    std::vector<std::string> allowedOrigins;
    unsigned threads = 0;
    log::Level logLevel = log::Level::Info;

    static Config fromEnvironment();
};

} // namespace relay
