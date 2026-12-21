// SPDX-License-Identifier: GPL-3.0-only
#include "core/Embedded.h"

#include <mutex>

#include "core/Fs.h"
#include "core/Paths.h"

namespace core::embedded {

namespace generated {
// defined in the generated EmbeddedFiles.cpp (cmake/EmbedFiles.cmake)
std::span<const unsigned char> lookup(std::string_view name);
}  // namespace generated

std::span<const unsigned char> file(std::string_view name)
{
    return generated::lookup(name);
}

Result<std::filesystem::path> extract(std::string_view name)
{
    static std::mutex s_mutex;
    std::lock_guard lock(s_mutex);
    const auto data = file(name);
    if (data.empty()) {
        return fail("The executable doesn't contain " + std::string(name) + ".");
    }
    const auto target = paths::cache() / "jars" / std::string(name);
    const std::string_view bytes(reinterpret_cast<const char*>(data.data()), data.size());
    if (auto existing = fs::readText(target); existing && *existing == bytes) {
        return target;
    }
    SKINNY_TRY(fs::writeAtomic(target, bytes));
    return target;
}

}  // namespace core::embedded
