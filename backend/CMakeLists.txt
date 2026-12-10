cmake_minimum_required(VERSION 3.25)

project(relay_socket_server VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

option(RELAY_WARNINGS "Enable compiler warnings" ON)
option(RELAY_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(RELAY_SANITIZERS "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(RELAY_BUILD_TESTS "Build the unit tests" ${PROJECT_IS_TOP_LEVEL})

set(RELAY_BOOST_VERSION 1.92.0)
set(RELAY_CPM_VERSION 0.43.2)

###############################################################################
# Dependencies
###############################################################################

# Boost.Asio, Beast and JSON are used header-only (Boost.JSON is compiled in src/BoostJson.cpp).
find_package(Boost 1.83 CONFIG QUIET)

if (Boost_FOUND)
    message(STATUS "Using system Boost ${Boost_VERSION}")
    set(RELAY_BOOST_TARGETS Boost::headers)
else()
    message(STATUS "Boost not found: downloading Boost ${RELAY_BOOST_VERSION} with CPM")

    set(CPM_DOWNLOAD_LOCATION "${CMAKE_BINARY_DIR}/cmake/CPM_${RELAY_CPM_VERSION}.cmake")
    if (NOT EXISTS "${CPM_DOWNLOAD_LOCATION}")
        file(DOWNLOAD
            "https://github.com/cpm-cmake/CPM.cmake/releases/download/v${RELAY_CPM_VERSION}/CPM.cmake"
            "${CPM_DOWNLOAD_LOCATION}"
            STATUS download_status)
        list(GET download_status 0 download_code)
        if (NOT download_code EQUAL 0)
            file(REMOVE "${CPM_DOWNLOAD_LOCATION}")
            message(FATAL_ERROR "Could not download CPM.cmake: ${download_status}")
        endif()
    endif()
    include("${CPM_DOWNLOAD_LOCATION}")

    CPMAddPackage(
        NAME Boost
        VERSION ${RELAY_BOOST_VERSION}
        URL "https://github.com/boostorg/boost/releases/download/boost-${RELAY_BOOST_VERSION}/boost-${RELAY_BOOST_VERSION}-cmake.tar.xz"
        URL_HASH SHA256=9bed76128d4e46755dbe818487788c6fceb6f72b378f4daa49b7e1e600d9088d
        SYSTEM YES
        OPTIONS
            "BOOST_ENABLE_CMAKE ON"
            "BOOST_SKIP_INSTALL_RULES ON"
            "BUILD_SHARED_LIBS OFF"
            "BOOST_INCLUDE_LIBRARIES asio\\\;beast\\\;json"
    )
    set(RELAY_BOOST_TARGETS Boost::asio Boost::beast Boost::json)
endif()

find_package(Threads REQUIRED)

###############################################################################
# Server library + executable
###############################################################################

add_library(relay_core STATIC
    src/BoostJson.cpp
    src/Commands.cpp
    src/Config.cpp
    src/Log.cpp
    src/Protocol.cpp
    src/Session.cpp
    src/SessionRegistry.cpp
    src/Store.cpp
)

target_include_directories(relay_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(relay_core PUBLIC ${RELAY_BOOST_TARGETS} Threads::Threads)
target_compile_definitions(relay_core
    PUBLIC
        BOOST_ASIO_NO_DEPRECATED
        BOOST_JSON_NO_LIB
        BOOST_CONTAINER_NO_LIB
    PRIVATE
        RELAY_DEFAULT_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Database"
        RELAY_DEFAULT_SEED_DIR="${CMAKE_CURRENT_SOURCE_DIR}/seed"
)

if (WIN32)
    target_link_libraries(relay_core PUBLIC ws2_32 mswsock)
    target_compile_definitions(relay_core PUBLIC _WIN32_WINNT=0x0A00)
endif()

if (RELAY_WARNINGS)
    if (MSVC)
        target_compile_options(relay_core PUBLIC /W4 $<$<BOOL:${RELAY_WARNINGS_AS_ERRORS}>:/WX>)
    else()
        target_compile_options(relay_core PUBLIC -Wall -Wextra -Wpedantic -Wshadow
            $<$<BOOL:${RELAY_WARNINGS_AS_ERRORS}>:-Werror>)
    endif()
endif()

if (RELAY_SANITIZERS AND NOT MSVC)
    target_compile_options(relay_core PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(relay_core PUBLIC -fsanitize=address,undefined)
endif()

add_executable(relay_socket_server src/main.cpp)
target_link_libraries(relay_socket_server PRIVATE relay_core)

install(TARGETS relay_socket_server DESTINATION bin)
install(DIRECTORY seed/ DESTINATION share/relay/seed PATTERN "README.md" EXCLUDE)

###############################################################################
# Tests
###############################################################################

if (RELAY_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
