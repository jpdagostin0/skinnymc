// SPDX-License-Identifier: GPL-3.0-only
#include "instances/Uuid.h"

#include <array>
#include <cstdint>
#include <mutex>
#include <random>

namespace instances {

std::string randomUuid()
{
    static std::mutex s_mutex;
    static std::mt19937_64 s_random{ (static_cast<std::uint64_t>(std::random_device{}()) << 32) ^ std::random_device{}() };

    std::array<std::uint8_t, 16> bytes{};
    {
        std::lock_guard lock(s_mutex);
        for (std::size_t i = 0; i < bytes.size(); i += 8) {
            const auto value = s_random();
            for (std::size_t j = 0; j < 8; ++j) {
                bytes[i + j] = static_cast<std::uint8_t>(value >> (8 * j));
            }
        }
    }
    bytes[6] = static_cast<std::uint8_t>((bytes[6] & 0x0f) | 0x40);  // version 4
    bytes[8] = static_cast<std::uint8_t>((bytes[8] & 0x3f) | 0x80);  // IETF variant

    static constexpr char s_hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(32);
    for (const auto byte : bytes) {
        out += s_hex[byte >> 4];
        out += s_hex[byte & 0x0f];
    }
    return out;
}

}  // namespace instances
