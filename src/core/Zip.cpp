// SPDX-License-Identifier: GPL-3.0-only
#include "core/Zip.h"

#include <memory>

#include <miniz.h>

#include "core/Fs.h"

namespace core::zip {

namespace {

struct Reader {
    mz_zip_archive zip{};
    bool open = false;
    ~Reader()
    {
        if (open) {
            mz_zip_reader_end(&zip);
        }
    }
};

Result<std::unique_ptr<Reader>> openReader(const std::filesystem::path& archive)
{
    auto reader = std::make_unique<Reader>();
    if (!mz_zip_reader_init_file(&reader->zip, archive.c_str(), 0)) {
        return fail("Couldn't open the archive " + archive.string() + ": " +
                    mz_zip_get_error_string(mz_zip_get_last_error(&reader->zip)) + ".");
    }
    reader->open = true;
    return reader;
}

}  // namespace

Result<std::vector<Entry>> list(const std::filesystem::path& archive)
{
    auto reader = openReader(archive);
    if (!reader) {
        return fail(reader.error());
    }
    std::vector<Entry> entries;
    const auto count = mz_zip_reader_get_num_files(&(*reader)->zip);
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat stat;
        if (mz_zip_reader_file_stat(&(*reader)->zip, i, &stat)) {
            entries.push_back({ stat.m_filename, stat.m_uncomp_size });
        }
    }
    return entries;
}

Result<std::string> read(const std::filesystem::path& archive, const std::string& entry)
{
    auto reader = openReader(archive);
    if (!reader) {
        return fail(reader.error());
    }
    std::size_t size = 0;
    void* data = mz_zip_reader_extract_file_to_heap(&(*reader)->zip, entry.c_str(), &size, 0);
    if (!data) {
        return fail(entry + " isn't in " + archive.filename().string() + ".");
    }
    std::string out(static_cast<const char*>(data), size);
    mz_free(data);
    return out;
}

Status extract(const std::filesystem::path& archive, const std::filesystem::path& target,
               const std::function<std::string(const std::string& entry)>& filter)
{
    auto reader = openReader(archive);
    if (!reader) {
        return fail(reader.error());
    }
    const auto root = std::filesystem::weakly_canonical(target);
    const auto count = mz_zip_reader_get_num_files(&(*reader)->zip);
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat stat;
        if (!mz_zip_reader_file_stat(&(*reader)->zip, i, &stat)) {
            continue;
        }
        const std::string name = stat.m_filename;
        const std::string relative = filter ? filter(name) : name;
        if (relative.empty()) {
            continue;
        }
        const auto destination = std::filesystem::weakly_canonical(root / relative);
        const auto [rootEnd, ignored] = std::mismatch(root.begin(), root.end(), destination.begin(), destination.end());
        if (rootEnd != root.end()) {
            return fail(archive.filename().string() + " contains an unsafe path: " + name + ".");
        }
        if (mz_zip_reader_is_file_a_directory(&(*reader)->zip, i)) {
            SKINNY_TRY(fs::ensureDir(destination));
            continue;
        }
        SKINNY_TRY(fs::ensureDir(destination.parent_path()));
        if (!mz_zip_reader_extract_to_file(&(*reader)->zip, i, destination.c_str(), 0)) {
            return fail("Couldn't extract " + name + " from " + archive.filename().string() + ".");
        }
    }
    return {};
}

Status create(const std::filesystem::path& archive, const std::vector<std::pair<std::string, std::filesystem::path>>& files)
{
    mz_zip_archive zip{};
    if (!mz_zip_writer_init_file(&zip, archive.c_str(), 0)) {
        return fail("Couldn't create " + archive.string() + ".");
    }
    for (const auto& [name, file] : files) {
        if (!mz_zip_writer_add_file(&zip, name.c_str(), file.c_str(), nullptr, 0, MZ_DEFAULT_COMPRESSION)) {
            mz_zip_writer_end(&zip);
            return fail("Couldn't add " + file.string() + " to " + archive.filename().string() + ".");
        }
    }
    const bool ok = mz_zip_writer_finalize_archive(&zip);
    mz_zip_writer_end(&zip);
    return ok ? Status{} : fail("Couldn't write " + archive.string() + ".");
}

}  // namespace core::zip
