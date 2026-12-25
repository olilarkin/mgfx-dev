#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace mgfx::js_detail {
// Both the runtime and the CLI packager must resolve the same module graph.
template<typename Reader>
std::optional<std::string> resolveModule(const std::filesystem::path& moduleDir,
                                         std::string_view specifier, Reader readFile) {
    std::filesystem::path importPath(specifier);
    std::filesystem::path resolvedPath;

    if (importPath.is_absolute()) {
        resolvedPath = importPath;
    } else {
        resolvedPath = moduleDir / importPath;
    }

    // QuickJS normalizes relative imports against the public module
    // name. Both three/webgpu and three/tsl import ./three.nodes.js in r188.
    constexpr std::string_view addons = "three/addons/";
    const bool sibling = specifier == "three/three.core.js" || specifier == "three/three.nodes.js";
    if (specifier == "three" || specifier == "three/webgpu" ||
#ifdef MGFX_HAS_WEBGL
        specifier == "three/webgl" ||
#endif
        specifier == "three/tsl" || sibling ||
        specifier.starts_with(addons)) {
        // Keep a single module identity across add-ons and application imports.
        if (specifier == "three")
#ifdef MGFX_HAS_WEBGL
            return "export * from 'three/webgl';";
#else
            return "export * from 'three/webgpu'; export { WebGPURenderer as WebGLRenderer } from 'three/webgpu';";
#endif
        auto dir = std::filesystem::absolute(moduleDir.empty() ? "." : moduleDir);
        while (!dir.empty()) {
            auto package = dir / "node_modules" / "three";
            if (std::filesystem::is_directory(package)) {
#ifdef MGFX_HAS_WEBGL
                if (specifier == "three/webgl")
                    return readFile(package / "build/three.module.js");
#endif
                if (specifier.starts_with(addons))
                    return readFile(package / "examples/jsm" / specifier.substr(addons.size()));
                if (specifier == "three/tsl")
                    return readFile(package / "build/three.tsl.js");
                if (sibling)
                    return readFile(package / "build" / importPath.filename());
                return readFile(package / "build/three.webgpu.js");
            }
            if (dir == dir.parent_path()) break;
            dir = dir.parent_path();
        }
    }
    return readFile(resolvedPath);
}
} // namespace mgfx::js_detail
