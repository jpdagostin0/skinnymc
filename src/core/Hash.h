// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

#include "core/Result.h"

namespace core::hash {

enum class Algorithm { Sha1, Sha256, Sha512 };

/// Lowercase hex digests (wolfCrypt).
std::string digest(Algorithm algorithm, std::string_view data);
Result<std::string> fileDigest(Algorithm algorithm, const std::filesystem::path& file);
inline std::string sha1(std::string_view data) { return digest(Algorithm::Sha1, data); }
inline std::string sha256(std::string_view data) { return digest(Algorithm::Sha256, data); }
inline std::string sha512(std::string_view data) { return digest(Algorithm::Sha512, data); }
/// Raw MD5 bytes (offline-player UUIDs: UUID v3 of "OfflinePlayer:<name>").
std::string md5Raw(std::string_view data);

/// CurseForge's file fingerprint: MurmurHash2 (seed 1) over the file without whitespace bytes (9, 10, 13, 32).
Result<std::uint32_t> curseForgeFingerprint(const std::filesystem::path& file);

}  // namespace core::hash
