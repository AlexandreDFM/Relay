#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace relay::crypto {

/// Fills a buffer from the operating system's secure random generator.
void randomBytes(void* buffer, std::size_t size);

/// Random string of [A-Za-z0-9] characters (no modulo bias).
std::string randomAlphanumeric(std::size_t length);

/// Random session token: 32 bytes (256 bits), base64url without padding (43 characters).
std::string newSessionToken();

/// Hex BLAKE2b-256 digest, used to store session tokens.
std::string hashToken(std::string_view token);

/// Argon2id cost parameters.
struct PasswordParams {
    std::uint32_t iterations = 2;
    std::uint32_t memoryKiB = 19 * 1024; // OWASP recommendation: 19 MiB, 2 iterations
    std::uint32_t parallelism = 1;
};

/// Hashes a password with Argon2id and a random salt; returns the encoded "$argon2id$..." string.
std::string hashPassword(std::string_view password, const PasswordParams& params = {});

/// Checks a password against an encoded Argon2id hash. Returns false for a malformed hash.
bool verifyPassword(std::string_view encodedHash, std::string_view password);

} // namespace relay::crypto
