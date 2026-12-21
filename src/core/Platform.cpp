// SPDX-License-Identifier: GPL-3.0-only
#include "core/Platform.h"

#include <algorithm>

#include <sys/utsname.h>
#include <unistd.h>

namespace core::platform {

std::string osName()
{
#if defined(__APPLE__)
    return "osx";
#elif defined(_WIN32)
    return "windows";
#else
    return "linux";
#endif
}

std::string archName()
{
#if defined(__x86_64__)
    return "x86_64";
#elif defined(__i386__)
    return "x86";
#elif defined(__aarch64__)
    return "arm64";
#elif defined(__arm__)
    return "arm32";
#elif defined(__riscv) && __riscv_xlen == 64
    return "riscv64";
#else
    utsname info{};
    uname(&info);
    return info.machine;
#endif
}

bool is64Bit()
{
    return sizeof(void*) == 8;
}

int totalMemoryMiB()
{
    const long pages = sysconf(_SC_PHYS_PAGES);
    const long pageSize = sysconf(_SC_PAGE_SIZE);
    if (pages <= 0 || pageSize <= 0) {
        return 4096;
    }
    return static_cast<int>(static_cast<long long>(pages) * pageSize / (1024 * 1024));
}

int defaultMaxJvmMemMiB()
{
    const int quarter = totalMemoryMiB() / 4;
    return std::clamp(quarter / 512 * 512, 512, 4096);
}

std::filesystem::path executablePath()
{
    std::error_code error;
    auto path = std::filesystem::read_symlink("/proc/self/exe", error);
    return error ? std::filesystem::path() : path;
}

std::string hostname()
{
    char buffer[256] = {};
    gethostname(buffer, sizeof buffer - 1);
    return buffer;
}

}  // namespace core::platform
