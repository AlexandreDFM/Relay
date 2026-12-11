#include "relay/Log.hpp"

#include <atomic>
#include <chrono>
#include <iostream>
#include <mutex>

namespace relay::log {

namespace {
    std::atomic<Level> currentLevel { Level::Info };
    std::mutex outputMutex;

    std::string_view label(Level level)
    {
        switch (level) {
        case Level::Debug:
            return "DEBUG";
        case Level::Info:
            return "INFO ";
        case Level::Warn:
            return "WARN ";
        case Level::Error:
            return "ERROR";
        }
        return "?    ";
    }
} // namespace

void setLevel(Level level)
{
    currentLevel.store(level);
}

Level level()
{
    return currentLevel.load();
}

Level parseLevel(std::string_view name, Level fallback)
{
    if (name == "debug")
        return Level::Debug;
    if (name == "info")
        return Level::Info;
    if (name == "warn")
        return Level::Warn;
    if (name == "error")
        return Level::Error;
    return fallback;
}

void write(Level level, std::string_view message)
{
    auto now = std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    std::lock_guard lock(outputMutex);
    std::clog << std::format("{:%FT%TZ} {} {}\n", now, label(level), message);
}

} // namespace relay::log
