cmake_minimum_required(VERSION 3.25)

project(relay_socket_server VERSION 2.0.0 LANGUAGES C CXX)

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
set(RELAY_SQLITE_VERSION 3550000) # SQLite 3.55.0
set(RELAY_ARGON2_VERSION 20190702)

###############################################################################
# Dependencies
###############################################################################

# CPM.cmake downloads pinned dependencies (set CPM_SOURCE_CACHE to share them between builds).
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

# Boost.Asio, Beast and JSON are used header-only (Boost.JSON is compiled in src/BoostJson.cpp).
find_package(Boost 1.83 CONFIG QUIET)

if (Boost_FOUND)
    message(STATUS "Using system Boost ${Boost_VERSION}")
    set(RELAY_BOOST_TARGETS Boost::headers)
else()
    message(STATUS "Boost not found: downloading Boost ${RELAY_BOOST_VERSION} with CPM")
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

# SQLite, compiled from the official amalgamation.
CPMAddPackage(
    NAME sqlite3
    URL "https://sqlite.org/2026/sqlite-amalgamation-${RELAY_SQLITE_VERSION}.zip"
    URL_HASH SHA256=c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782
    DOWNLOAD_ONLY YES
)
add_library(relay_sqlite STATIC "${sqlite3_SOURCE_DIR}/sqlite3.c")
target_include_directories(relay_sqlite SYSTEM PUBLIC "${sqlite3_SOURCE_DIR}")
target_compile_definitions(relay_sqlite PRIVATE
    SQLITE_THREADSAFE=2          # one connection, guarded by the server
    SQLITE_DQS=0
    SQLITE_DEFAULT_FOREIGN_KEYS=1
    SQLITE_DEFAULT_WAL_SYNCHRONOUS=1
    SQLITE_OMIT_LOAD_EXTENSION
    SQLITE_OMIT_DEPRECATED
)
set_target_properties(relay_sqlite PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Argon2 reference implementation (password hashing) and its BLAKE2b (token hashing).
CPMAddPackage(
    NAME argon2
    URL "https://github.com/P-H-C/phc-winner-argon2/archive/refs/tags/${RELAY_ARGON2_VERSION}.tar.gz"
    URL_HASH SHA256=daf972a89577f8772602bf2eb38b6a3dd3d922bf5724d45e7f9589b5e830442c
    DOWNLOAD_ONLY YES
)
add_library(relay_argon2 STATIC
    "${argon2_SOURCE_DIR}/src/argon2.c"
    "${argon2_SOURCE_DIR}/src/core.c"
    "${argon2_SOURCE_DIR}/src/encoding.c"
    "${argon2_SOURCE_DIR}/src/ref.c"
    "${argon2_SOURCE_DIR}/src/blake2/blake2b.c"
)
target_include_directories(relay_argon2 SYSTEM PUBLIC "${argon2_SOURCE_DIR}/include" "${argon2_SOURCE_DIR}/src")
target_compile_definitions(relay_argon2 PUBLIC ARGON2_NO_THREADS)

if (NOT MSVC)
    target_compile_options(relay_sqlite PRIVATE -w)
    target_compile_options(relay_argon2 PRIVATE -w)
endif()

find_package(Threads REQUIRED)

###############################################################################
# Server library + executable
###############################################################################

# Database migrations (migrations/*.sql) are compiled into the server.
file(GLOB RELAY_MIGRATION_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/migrations/*.sql")
list(SORT RELAY_MIGRATION_FILES)
set(RELAY_MIGRATIONS_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedMigrations.cpp")
add_custom_command(
    OUTPUT "${RELAY_MIGRATIONS_CPP}"
    COMMAND ${CMAKE_COMMAND} -DOUTPUT=${RELAY_MIGRATIONS_CPP} "-DINPUTS=${RELAY_MIGRATION_FILES}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedMigrations.cmake"
    DEPENDS ${RELAY_MIGRATION_FILES} "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedMigrations.cmake"
    COMMENT "Embedding database migrations"
    VERBATIM
)

add_library(relay_core STATIC
    src/BoostJson.cpp
    src/Config.cpp
    src/Log.cpp
    src/Model.cpp
    src/Protocol.cpp
    src/Router.cpp
    src/db/Database.cpp
    src/db/LegacyImport.cpp
    src/db/Migrations.cpp
    src/handlers/AuthHandlers.cpp
    src/handlers/ChatHandlers.cpp
    src/net/Listener.cpp
    src/net/Session.cpp
    src/net/SessionRegistry.cpp
    src/security/Crypto.cpp
    src/security/RateLimiter.cpp
    src/services/AuthService.cpp
    src/services/ChatService.cpp
    "${RELAY_MIGRATIONS_CPP}"
)

target_include_directories(relay_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(relay_core PUBLIC ${RELAY_BOOST_TARGETS} relay_sqlite relay_argon2 Threads::Threads)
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
    target_link_libraries(relay_core PUBLIC ws2_32 mswsock bcrypt)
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
