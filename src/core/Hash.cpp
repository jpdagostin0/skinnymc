// SPDX-License-Identifier: GPL-3.0-only
#include "core/Hash.h"

#include <fstream>
#include <vector>

#include <wolfssl/options.h>
#include <wolfssl/wolfcrypt/md5.h>
#include <wolfssl/wolfcrypt/sha.h>
#include <wolfssl/wolfcrypt/sha256.h>
#include <wolfssl/wolfcrypt/sha512.h>
#include <wolfssl/wolfcrypt/hash.h>

// wolfSSL's compatibility macros (Sha256 -> wc_Sha256, ...) would rename our enum values
#undef Sha
#undef Sha256
#undef Sha512

namespace core::hash {

namespace {

std::string hex(const unsigned char* bytes, std::size_t size)
{
    static constexpr char s_digits[] = "0123456789abcdef";
    std::string out(size * 2, '0');
    for (std::size_t i = 0; i < size; ++i) {
        out[i * 2] = s_digits[bytes[i] >> 4];
        out[i * 2 + 1] = s_digits[bytes[i] & 15];
    }
    return out;
}

/// Feeds \a feed's chunks to the algorithm's streaming interface.
template <typename Feed>
std::string run(Algorithm algorithm, Feed&& feed)
{
    unsigned char out[WC_SHA512_DIGEST_SIZE];
    switch (algorithm) {
        case Algorithm::Sha1: {
            wc_Sha ctx;
            wc_InitSha(&ctx);
            feed([&](const unsigned char* data, unsigned size) { wc_ShaUpdate(&ctx, data, size); });
            wc_ShaFinal(&ctx, out);
            wc_ShaFree(&ctx);
            return hex(out, WC_SHA_DIGEST_SIZE);
        }
        case Algorithm::Sha256: {
            wc_Sha256 ctx;
            wc_InitSha256(&ctx);
            feed([&](const unsigned char* data, unsigned size) { wc_Sha256Update(&ctx, data, size); });
            wc_Sha256Final(&ctx, out);
            wc_Sha256Free(&ctx);
            return hex(out, WC_SHA256_DIGEST_SIZE);
        }
        case Algorithm::Sha512: {
            wc_Sha512 ctx;
            wc_InitSha512(&ctx);
            feed([&](const unsigned char* data, unsigned size) { wc_Sha512Update(&ctx, data, size); });
            wc_Sha512Final(&ctx, out);
            wc_Sha512Free(&ctx);
            return hex(out, WC_SHA512_DIGEST_SIZE);
        }
    }
    return {};
}

}  // namespace

std::string digest(Algorithm algorithm, std::string_view data)
{
    return run(algorithm, [&](auto update) {
        update(reinterpret_cast<const unsigned char*>(data.data()), static_cast<unsigned>(data.size()));
    });
}

Result<std::string> fileDigest(Algorithm algorithm, const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return fail("Couldn't open " + file.string() + ".");
    }
    std::vector<char> buffer(1 << 16);
    return run(algorithm, [&](auto update) {
        while (in) {
            in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
            if (const auto got = in.gcount(); got > 0) {
                update(reinterpret_cast<const unsigned char*>(buffer.data()), static_cast<unsigned>(got));
            }
        }
    });
}

std::string md5Raw(std::string_view data)
{
    unsigned char out[WC_MD5_DIGEST_SIZE];
    wc_Md5Hash(reinterpret_cast<const unsigned char*>(data.data()), static_cast<unsigned>(data.size()), out);
    return std::string(reinterpret_cast<const char*>(out), sizeof out);
}

Result<std::uint32_t> curseForgeFingerprint(const std::filesystem::path& file)
{
    auto bytes = std::ifstream(file, std::ios::binary);
    if (!bytes) {
        return fail("Couldn't open " + file.string() + ".");
    }
    std::string data((std::istreambuf_iterator<char>(bytes)), std::istreambuf_iterator<char>());
    std::erase_if(data, [](char c) { return c == 9 || c == 10 || c == 13 || c == 32; });

    constexpr std::uint32_t m = 0x5bd1e995;
    constexpr int r = 24;
    std::uint32_t h = 1 ^ static_cast<std::uint32_t>(data.size());
    const auto* p = reinterpret_cast<const unsigned char*>(data.data());
    std::size_t len = data.size();
    while (len >= 4) {
        std::uint32_t k = p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
        k *= m;
        k ^= k >> r;
        k *= m;
        h *= m;
        h ^= k;
        p += 4;
        len -= 4;
    }
    switch (len) {
        case 3: h ^= static_cast<std::uint32_t>(p[2]) << 16; [[fallthrough]];
        case 2: h ^= static_cast<std::uint32_t>(p[1]) << 8; [[fallthrough]];
        case 1: h ^= p[0]; h *= m;
    }
    h ^= h >> 13;
    h *= m;
    h ^= h >> 15;
    return h;
}

}  // namespace core::hash
