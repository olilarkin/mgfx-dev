#include "bundle.h"
#include "tool.h"

#include <mach-o/getsect.h>
#include <mach-o/ldsyms.h>
#include <stdio.h>
#include <system_error>

void writeMacSaver(const fs::path& output, const std::string& entry,
                   const Files& files, const std::string& backend) {
    const bool replace = fs::exists(output);
    if (fs::is_symlink(output) || (replace &&
        !fs::is_regular_file(output / "Contents/MacOS/MGFXSaver")))
        throw std::runtime_error("Expected an MGFX screen saver at " + output.string());

    fs::create_directories(output.parent_path());
    bundle::TempDirectory temp(output.parent_path());
    auto archive = temp.path / "template.zip";
    unsigned long size = 0;
    auto bytes = getsectiondata(&_mh_execute_header, "__DATA_CONST", "__mgfx_saver", &size);
    if (!bytes || !size) throw std::runtime_error("Missing screen saver template");
    std::ofstream out(archive, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.write(reinterpret_cast<const char*>(bytes), size);
    out.close();

    const char* unzip[] = {"/usr/bin/unzip", "-q", archive.c_str(), "-d", temp.path.c_str(), nullptr};
    auto result = mgfx_cli::runTool(unzip, "Cannot launch unzip");
    if (result.status) throw std::runtime_error("Cannot unpack screen saver: " + result.output);

    auto project = temp.path / "project";
    for (const auto& [name, source] : files) {
        if (replace && overlapsOutput(output, source))
            throw std::runtime_error("Output overlaps input: " + name);
        auto dest = temp.path / checkedPath(name);
        fs::create_directories(dest.parent_path());
        fs::copy_file(source, dest);
    }
    auto script = temp.path / "package.sh";
    auto host = temp.path / MGFX_SAVER_HOST;
    auto title = output.stem();
    const char* args[] = {"/bin/bash", script.c_str(), host.c_str(), project.c_str(),
                          backend.c_str(), temp.path.c_str(), entry.c_str(), title.c_str(), nullptr};
    result = mgfx_cli::runTool(args, "Cannot launch screen saver packaging");
    if (result.status) throw std::runtime_error("Screen saver packaging failed: " + result.output);

    // Publish only a verified bundle. Swapping leaves the previous version in temp.
    auto staged = temp.path / "MGFX Sketch.saver";
    if (renamex_np(staged.c_str(), output.c_str(), replace ? RENAME_SWAP : RENAME_EXCL))
        throw std::system_error(errno, std::generic_category(), output.string());
}
