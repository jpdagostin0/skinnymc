// SPDX-License-Identifier: GPL-3.0-only
#include "core/Fs.h"

#include <fstream>
#include <random>
#include <system_error>

namespace core::fs {

Result<std::string> readText(const path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return fail("Couldn't open " + file.string() + ".");
    }
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) {
        return fail("Couldn't read " + file.string() + ".");
    }
    return data;
}

Status ensureDir(const path& dir)
{
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    if (error) {
        return fail("Couldn't create " + dir.string() + ": " + error.message() + ".");
    }
    return {};
}

Status writeAtomic(const path& file, std::string_view data)
{
    if (file.has_parent_path()) {
        SKINNY_TRY(ensureDir(file.parent_path()));
    }
    static thread_local std::mt19937 s_random{ std::random_device{}() };
    const path temp = file.string() + ".tmp" + std::to_string(s_random() % 1000000);
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        out.close();
        if (!out) {
            std::error_code ignored;
            std::filesystem::remove(temp, ignored);
            return fail("Couldn't write " + file.string() + ".");
        }
    }
    std::error_code error;
    std::filesystem::rename(temp, file, error);
    if (error) {
        std::filesystem::remove(temp, error);
        return fail("Couldn't write " + file.string() + ": " + error.message() + ".");
    }
    return {};
}

Status copyTree(const path& from, const path& to)
{
    std::error_code error;
    std::filesystem::copy(from, to,
                          std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing |
                              std::filesystem::copy_options::copy_symlinks,
                          error);
    if (error) {
        return fail("Couldn't copy " + from.string() + " to " + to.string() + ": " + error.message() + ".");
    }
    return {};
}

Status removeAll(const path& p)
{
    std::error_code error;
    std::filesystem::remove_all(p, error);
    if (error) {
        return fail("Couldn't delete " + p.string() + ": " + error.message() + ".");
    }
    return {};
}

std::string sanitizeName(std::string name)
{
    for (auto& c : name) {
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|' ||
            static_cast<unsigned char>(c) < 0x20) {
            c = '_';
        }
    }
    while (!name.empty() && (name.back() == '.' || name.back() == ' ')) {
        name.pop_back();
    }
    while (!name.empty() && name.front() == ' ') {
        name.erase(0, 1);
    }
    return name.empty() || name == "." || name == ".." ? "instance" : name;
}

path uniqueName(const path& dir, std::string name)
{
    name = sanitizeName(std::move(name));
    std::error_code error;
    path candidate = dir / name;
    for (int n = 2; std::filesystem::exists(candidate, error); ++n) {
        candidate = dir / (name + " (" + std::to_string(n) + ")");
    }
    return candidate;
}

}  // namespace core::fs
