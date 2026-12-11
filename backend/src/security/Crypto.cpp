#include "relay/security/Crypto.hpp"

#include <argon2.h>
#include <array>
#include <blake2/blake2.h>
#include <format>
#include <stdexcept>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
// windows.h first
#include <bcrypt.h>
#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
#include <cstdlib>
#else
#include <cerrno>
#include <sys/random.h>
#endif

namespace relay::crypto {

namespace {
    constexpr std::size_t saltSize = 16;
    constexpr std::size_t passwordHashSize = 32;
    constexpr std::size_t tokenBytes = 32;
    constexpr std::size_t tokenDigestSize = 32;

    std::string toHex(const unsigned char* data, std::size_t size)
    {
        static constexpr std::string_view digits = "0123456789abcdef";
        std::string hex;
        hex.reserve(size * 2);
        for (std::size_t i = 0; i < size; ++i) {
            hex += digits[data[i] >> 4U];
            hex += digits[data[i] & 0x0fU];
        }
        return hex;
    }

    std::string base64url(const unsigned char* data, std::size_t size)
    {
        static constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
        std::string out;
        out.reserve((size * 4 + 2) / 3);
        std::size_t i = 0;
        for (; i + 2 < size; i += 3) {
            const std::uint32_t chunk = (std::uint32_t { data[i] } << 16U) | (std::uint32_t { data[i + 1] } << 8U)
                | std::uint32_t { data[i + 2] };
            out += alphabet[(chunk >> 18U) & 0x3fU];
            out += alphabet[(chunk >> 12U) & 0x3fU];
            out += alphabet[(chunk >> 6U) & 0x3fU];
            out += alphabet[chunk & 0x3fU];
        }
        if (const std::size_t rest = size - i; rest > 0) {
            std::uint32_t chunk = std::uint32_t { data[i] } << 16U;
            if (rest == 2)
                chunk |= std::uint32_t { data[i + 1] } << 8U;
            out += alphabet[(chunk >> 18U) & 0x3fU];
            out += alphabet[(chunk >> 12U) & 0x3fU];
            if (rest == 2)
                out += alphabet[(chunk >> 6U) & 0x3fU];
        }
        return out;
    }
} // namespace

void randomBytes(void* buffer, std::size_t size)
{
#if defined(_WIN32)
    if (!BCRYPT_SUCCESS(BCryptGenRandom(
            nullptr, static_cast<PUCHAR>(buffer), static_cast<ULONG>(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG)))
        throw std::runtime_error("BCryptGenRandom failed");
#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
    arc4random_buf(buffer, size);
#else
    auto* out = static_cast<unsigned char*>(buffer);
    while (size > 0) {
        const ssize_t read = getrandom(out, size, 0);
        if (read < 0) {
            if (errno == EINTR)
                continue;
            throw std::runtime_error("getrandom failed");
        }
        out += read;
        size -= static_cast<std::size_t>(read);
    }
#endif
}

std::string randomAlphanumeric(std::size_t length)
{
    static constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    // 62 * 4 = 248: bytes >= 248 are rejected so that every character is equally likely.
    constexpr unsigned limit = 248;
    std::string result;
    result.reserve(length);
    std::array<unsigned char, 64> pool {};
    while (result.size() < length) {
        randomBytes(pool.data(), pool.size());
        for (unsigned char byte : pool) {
            if (byte >= limit)
                continue;
            result += alphabet[byte % alphabet.size()];
            if (result.size() == length)
                break;
        }
    }
    return result;
}

std::string newSessionToken()
{
    std::array<unsigned char, tokenBytes> bytes {};
    randomBytes(bytes.data(), bytes.size());
    return base64url(bytes.data(), bytes.size());
}

std::string hashToken(std::string_view token)
{
    std::array<unsigned char, tokenDigestSize> digest {};
    if (blake2b(digest.data(), digest.size(), token.data(), token.size(), nullptr, 0) != 0)
        throw std::runtime_error("BLAKE2b failed");
    return toHex(digest.data(), digest.size());
}

std::string hashPassword(std::string_view password, const PasswordParams& params)
{
    std::array<unsigned char, saltSize> salt {};
    randomBytes(salt.data(), salt.size());

    const std::size_t encodedSize = argon2_encodedlen(params.iterations, params.memoryKiB, params.parallelism,
        static_cast<std::uint32_t>(salt.size()), static_cast<std::uint32_t>(passwordHashSize), Argon2_id);
    std::vector<char> encoded(encodedSize);

    const int code = argon2id_hash_encoded(params.iterations, params.memoryKiB, params.parallelism, password.data(),
        password.size(), salt.data(), salt.size(), passwordHashSize, encoded.data(), encoded.size());
    if (code != ARGON2_OK)
        throw std::runtime_error(std::format("Argon2 failed: {}", argon2_error_message(code)));
    return { encoded.data() };
}

bool verifyPassword(std::string_view encodedHash, std::string_view password)
{
    if (!encodedHash.starts_with("$argon2id$"))
        return false;
    const std::string encoded(encodedHash);
    return argon2id_verify(encoded.c_str(), password.data(), password.size()) == ARGON2_OK;
}

} // namespace relay::crypto
