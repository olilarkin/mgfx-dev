#pragma once

#include "project.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <random>
#include <string_view>

// [optional launcher][entry][name, size, bytes] ... [payload size][magic].
// Integers are little-endian uint64, strings are length-prefixed.
namespace bundle {
constexpr std::string_view magic = "MGFXBND1";
constexpr std::string_view saverMagic = "MGFXSCR1";
#ifdef _WIN32
void useGuiSubsystem(std::ostream& out);
#endif

inline void number(std::ostream& out, uint64_t value) {
    for (int i = 0; i < 8; ++i, value >>= 8) out.put(static_cast<char>(value));
}

inline uint64_t number(std::istream& in) {
    uint64_t result = 0;
    for (int i = 0; i < 64; i += 8)
        result |= static_cast<uint64_t>(in.get()) << i;
    return result;
}

inline void put(std::ostream& out, const std::string& value) {
    number(out, value.size());
    out.write(value.data(), static_cast<std::streamsize>(value.size()));
}

inline std::string get(std::istream& in) {
    const auto size = number(in);
    if (size > 32768) throw std::runtime_error("Invalid bundle name length");
    std::string value(static_cast<size_t>(size), '\0');
    in.read(value.data(), static_cast<std::streamsize>(size));
    return value;
}

inline void copy(std::istream& in, std::ostream& out, uint64_t remaining) {
    std::array<char, 65536> buffer;
    while (remaining) {
        auto n = static_cast<std::streamsize>(std::min<uint64_t>(remaining, buffer.size()));
        in.read(buffer.data(), n);
        out.write(buffer.data(), n);
        remaining -= n;
    }
}

struct TempDirectory {
    fs::path path;
    explicit TempDirectory(const fs::path& parent) {
        std::random_device random;
        path = parent / ("mgfx-" + std::to_string(random()) + "-" + std::to_string(random()));
        if (!fs::create_directory(path)) throw std::runtime_error("Cannot create temporary directory");
        fs::permissions(path, fs::perms::owner_all);
    }
    ~TempDirectory() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

inline void executable(const fs::path& path) {
    fs::permissions(path, fs::perms::owner_exec, fs::perm_options::add);
}

inline void write(const fs::path& output, const fs::path& launcher,
                  const std::string& entry, const Files& files,
                  const std::string& saverMode = {},
                  void (*packLauncher)(const fs::path&) = nullptr) {
    if (fs::exists(output)) {
        if (!fs::is_regular_file(output) || (!launcher.empty() && fs::equivalent(output, launcher)))
            throw std::runtime_error("Invalid output file");
        for (auto& [name, file] : files)
            if (fs::equivalent(output, file)) throw std::runtime_error("Output overlaps input: " + name);
    }
    fs::create_directories(output.parent_path());
    TempDirectory temp(output.parent_path());
    auto staged = temp.path / (saverMode.empty() ? "output.exe" : "output.scr");
    std::ofstream out(staged, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    auto append = [&](const fs::path& file, bool recordSize) {
        std::ifstream in(file, std::ios::binary);
        in.exceptions(std::ios::badbit | std::ios::failbit);
        auto size = fs::file_size(file);
        if (recordSize) number(out, size);
        copy(in, out, size);
    };
    if (!launcher.empty()) append(launcher, false);
#ifdef _WIN32
    if (!saverMode.empty()) {
        useGuiSubsystem(out);
        out.seekp(0, std::ios::end);
    }
#endif
    // Compress only the native launcher. The project and footer must remain
    // directly readable, independent of how a packer handles trailing data.
    if (packLauncher) {
        out.close();
        packLauncher(staged);
        out.open(staged, std::ios::binary | std::ios::app);
        out.seekp(0, std::ios::end);
    }
    auto start = out.tellp();
    if (!saverMode.empty()) put(out, saverMode);
    put(out, entry);
    for (auto& [name, file] : files) {
        put(out, name);
        append(file, true);
    }
    number(out, out.tellp() - start);
    out << (saverMode.empty() ? magic : saverMagic);
    out.close();
    if (!launcher.empty()) executable(staged);
    fs::rename(staged, output);
}

inline bool hasFooter(const fs::path& file, std::string_view expected = magic) {
    std::ifstream in(file, std::ios::binary);
    in.seekg(-8, std::ios::end);
    char tag[8];
    return in.read(tag, 8) && std::string_view(tag, 8) == expected;
}

// A .bundle contains only project files and cannot supply or replace any
// of the runtime's native libraries.
inline fs::path extract(const fs::path& file, const fs::path& dest, bool embedded,
                        std::string* saverMode = nullptr) {
    std::ifstream in(file, std::ios::binary);
    in.exceptions(std::ios::badbit | std::ios::failbit);
    auto length = fs::file_size(file);
    if (length < 16) throw std::runtime_error("Truncated bundle");
    auto end = length - 16;
    in.seekg(static_cast<std::streamoff>(end));
    auto size = number(in);
    char tag[8];
    in.read(tag, 8);
    if (std::string_view(tag, 8) != (saverMode ? saverMagic : magic))
        throw std::runtime_error("Invalid MGFX bundle");
    if (size > end || (!embedded && size != end)) throw std::runtime_error("Invalid bundle size");
    in.seekg(static_cast<std::streamoff>(end - size));
    if (saverMode) *saverMode = get(in);
    auto entry = dest / "project" / checkedPath(get(in));
    while (static_cast<uint64_t>(in.tellg()) < end) {
        auto name = get(in);
        if (!name.starts_with("project/"))
            throw std::runtime_error("Unexpected bundle file");
        auto path = dest / checkedPath(name);
        auto bytes = number(in);
        auto pos = static_cast<uint64_t>(in.tellg());
        if (pos > end || bytes > end - pos || fs::exists(path))
            throw std::runtime_error("Invalid bundle record: " + name);
        fs::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::binary);
        out.exceptions(std::ios::badbit | std::ios::failbit);
        copy(in, out, bytes);
        out.close();
    }
    if (!fs::is_regular_file(entry)) throw std::runtime_error("Missing bundle entry");
    return entry;
}
} // namespace bundle
