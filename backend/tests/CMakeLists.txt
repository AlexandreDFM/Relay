set(RELAY_CATCH2_VERSION 3.16.1)

find_package(Catch2 3 CONFIG QUIET)

if (NOT Catch2_FOUND)
    if (NOT COMMAND CPMAddPackage)
        set(CPM_DOWNLOAD_LOCATION "${CMAKE_BINARY_DIR}/cmake/CPM_${RELAY_CPM_VERSION}.cmake")
        if (NOT EXISTS "${CPM_DOWNLOAD_LOCATION}")
            file(DOWNLOAD
                "https://github.com/cpm-cmake/CPM.cmake/releases/download/v${RELAY_CPM_VERSION}/CPM.cmake"
                "${CPM_DOWNLOAD_LOCATION}")
        endif()
        include("${CPM_DOWNLOAD_LOCATION}")
    endif()
    CPMAddPackage(
        NAME Catch2
        GITHUB_REPOSITORY catchorg/Catch2
        VERSION ${RELAY_CATCH2_VERSION}
        SYSTEM YES
        OPTIONS "CATCH_INSTALL_DOCS OFF" "CATCH_INSTALL_EXTRAS OFF"
    )
    list(APPEND CMAKE_MODULE_PATH ${Catch2_SOURCE_DIR}/extras)
endif()

include(Catch)

add_executable(relay_tests
    ProtocolTests.cpp
    StoreTests.cpp
    CommandsTests.cpp
)
target_link_libraries(relay_tests PRIVATE relay_core Catch2::Catch2WithMain)
target_compile_definitions(relay_tests PRIVATE RELAY_SEED_DIR="${PROJECT_SOURCE_DIR}/seed")

catch_discover_tests(relay_tests)
