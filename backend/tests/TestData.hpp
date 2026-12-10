#pragma once

#include "relay/Store.hpp"

#include <filesystem>
#include <string>

/// Temporary data directory initialized from the demo seed, removed at the end of the test.
class TestData {
public:
    TestData()
        : path(std::filesystem::temp_directory_path() / ("relay-test-" + relay::randomToken(10)))
    {
        relay::Store::seedIfEmpty(path, RELAY_SEED_DIR);
    }

    ~TestData()
    {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }

    TestData(const TestData&) = delete;
    TestData& operator=(const TestData&) = delete;

    std::filesystem::path path;
};
