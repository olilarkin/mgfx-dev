#pragma once

#include "project.h"
#include <cctype>
#include <iterator>
#include <set>
#include <string_view>
#include <vector>

// Compile only follows imports. A file that a script loads by name at run time
// (Audio.load('sounds/shoot.wav')) has to be included by hand, and leaving it
// out shows only when the result runs. Find quoted paths in the packaged
// scripts that name a file beside the entry which is not packaged. Paths that
// are put together at run time cannot be found this way.
inline std::set<fs::path> findUnpacked(const Project& project, const fs::path& output) {
    std::set<fs::path> packed, missing;
    std::set<std::string, std::less<>> seen;
    for (const auto& [name, file] : project.files) packed.insert(file);

    auto check = [&](std::string_view text) {
        if (text.starts_with("res://")) text.remove_prefix(6);
        // Only text that looks like a file name with an extension is worth a look on the disk.
        const auto dot = text.rfind('.');
        if (text.empty() || text.size() > 260 || dot == text.npos || dot + 1 == text.size() || text.size() - dot > 8) return;
        for (char ch : text.substr(dot + 1))
            if (!std::isalnum(static_cast<unsigned char>(ch))) return;
        if (text.find_first_of("\\:*?<>|") != text.npos || !seen.emplace(text).second) return;
        std::error_code error;
        const auto file = fs::canonical(project.entry.parent_path() / fs::path(std::u8string(text.begin(), text.end())), error);
        if (!error && fs::is_regular_file(file, error) && file != output && file != project.entry && !packed.contains(file))
            missing.insert(file);
    };

    for (const auto& [name, file] : project.files) {
        if (!name.ends_with(".js") && !name.ends_with(".mjs")) continue;
        std::ifstream in(file, std::ios::binary);
        const std::string source(std::istreambuf_iterator<char>(in), {});
        // Try each quote as an opening one, so an apostrophe in a comment does
        // not turn the strings after it inside out.
        constexpr std::string_view quotes = "'\"`";
        for (size_t at = 0; (at = source.find_first_of(quotes, at)) != source.npos; ++at) {
            const char ends[] = {source[at], '\n', 0};
            const auto end = source.find_first_of(ends, at + 1);
            if (end == source.npos || source[end] == '\n') continue;
            check(std::string_view(source).substr(at + 1, end - at - 1));
        }
    }
    return missing;
}

// One message per folder, with the --include that would add its files.
inline std::vector<std::string> describeUnpacked(const std::set<fs::path>& files, const fs::path& entry) {
    const auto cwd = fs::canonical(fs::current_path());
    const auto script = entry.lexically_relative(cwd).generic_string();
    std::map<fs::path, std::vector<fs::path>> folders;
    for (const auto& file : files) folders[file.parent_path()].push_back(file);

    auto shown = [&](const fs::path& path) { return path.lexically_relative(cwd).generic_string(); };
    auto option = [&](const fs::path& path) {
        auto name = shown(path);
        return " --include " + (name.find(' ') == name.npos ? name : '"' + name + '"');
    };
    std::vector<std::string> messages;
    for (const auto& [folder, members] : folders) {
        // Suggest a folder of assets, but not one that has the script itself in it.
        const auto below = entry.lexically_relative(folder);
        const bool whole = !below.empty() && *below.begin() == "..";
        std::string names, options;
        for (size_t i = 0; i < members.size(); ++i) {
            if (i < 3) names += (i ? ", " : "") + shown(members[i]);
            if (!whole) options += option(members[i]);
        }
        if (members.size() > 3) names += " and " + std::to_string(members.size() - 3) + " more";
        messages.push_back(script + " uses " + names + ", not included (add" +
                           (whole ? option(folder) : options) + ")");
    }
    return messages;
}
