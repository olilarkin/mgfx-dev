#pragma once

#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#ifdef MGFX_CLI_QUICKJS
#include <quickjs.h>
#include "../../src/js/mgfx_js_modules.h"
#endif

namespace fs = std::filesystem;
using Files = std::map<std::string, fs::path>;

inline fs::path checkedPath(const std::string& name) {
    fs::path path(name);
    if (name.empty() || name.find_first_of("\\:") != std::string::npos ||
        name.find('\0') != std::string::npos || path.has_root_path())
        throw std::runtime_error("Invalid bundle path: " + name);
    for (const auto& part : path) {
        if (part.empty() || part == "." || part == "..")
            throw std::runtime_error("Invalid bundle path: " + name);
#ifdef _WIN32
        if (part.native().back() == L'.' || part.native().back() == L' ')
            throw std::runtime_error("Invalid Windows path: " + name);
#endif
    }
    return path;
}

// A macOS saver is a directory. Replacing it must never remove an input.
inline bool overlapsOutput(const fs::path& output, const fs::path& input) {
    if (!fs::exists(output)) return false;
    if (!fs::is_directory(output)) return fs::equivalent(output, input);
    auto relative = fs::canonical(input).lexically_relative(fs::canonical(output));
    return !relative.empty() && *relative.begin() != "..";
}

struct ModuleError : std::runtime_error {
    std::string stack;
    ModuleError(const std::string& message, std::string trace)
        : std::runtime_error(message), stack(std::move(trace)) {}
};

struct Project {
    fs::path root;
    fs::path entry;
    Files files;

    std::string add(const fs::path& file, const fs::path& bundlePath = {}) {
        auto source = fs::canonical(file);
        auto relative = source.lexically_relative(root);
        if (relative.empty() || *relative.begin() == ".." || !fs::is_regular_file(source))
            throw std::runtime_error("Expected a file under --root: " + file.string());
        auto name = (bundlePath.empty() ? relative : bundlePath).generic_string();
        checkedPath(name);
        auto [it, inserted] = files.emplace("project/" + name, source);
        if (!inserted && it->second != source)
            throw std::runtime_error("Conflicting files at bundle path: " + name);
        return name;
    }

    void addPixi(const fs::path& module) {
        // Package managers may symlink node_modules to a store. Validate the
        // real files against --root but preserve the runtime lookup path.
        auto package = module.parent_path().parent_path();
        auto relative = package.lexically_relative(root);
        add(module, relative / "dist/pixi.mjs");
        if (fs::is_regular_file(package / "LICENSE"))
            add(package / "LICENSE", relative / "LICENSE");
    }

#ifdef MGFX_CLI_QUICKJS
    // QuickJS resolves static imports and re-exports in compile-only mode.
    // No application code runs while collecting dependencies.
    static JSModuleDef* load(JSContext* ctx, const char* name, void* opaque) {
        auto& self = *static_cast<Project*>(opaque);
        try {
            auto source = mgfx::js_detail::resolveModule(self.entry.parent_path(), name,
                [&](const fs::path& file) -> std::optional<std::string> {
                    if (std::string_view(name) == "pixi.js/dist/pixi.mjs") self.addPixi(file);
                    else self.add(file);
                    std::ifstream input(file, std::ios::binary);
                    if (!input) throw std::runtime_error("Cannot read " + file.string());
                    return std::string(std::istreambuf_iterator<char>(input), {});
                });
            if (!source) throw std::runtime_error("Missing module");
            auto value = JS_Eval(ctx, source->data(), source->size(), name,
                                 JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
            if (JS_IsException(value)) return nullptr;
            auto* module = static_cast<JSModuleDef*>(JS_VALUE_GET_PTR(value));
            JS_FreeValue(ctx, value);
            return module;
        } catch (const std::exception& e) {
            JS_ThrowReferenceError(ctx, "%s: %s", name, e.what());
            return nullptr;
        }
    }

    void collectImports() {
        std::unique_ptr<JSRuntime, decltype(&JS_FreeRuntime)> rt(JS_NewRuntime(), JS_FreeRuntime);
        if (!rt) throw std::bad_alloc();
        std::unique_ptr<JSContext, decltype(&JS_FreeContext)> ctx(JS_NewContext(rt.get()), JS_FreeContext);
        if (!ctx) throw std::bad_alloc();
        JS_SetModuleLoaderFunc(rt.get(), nullptr, load, this);
        if (!load(ctx.get(), entry.filename().string().c_str(), this)) {
            auto error = JS_GetException(ctx.get());
            const char* message = JS_ToCString(ctx.get(), error);
            std::string detail = message ? message : "Cannot resolve modules";
            JS_FreeCString(ctx.get(), message);
            auto trace = JS_GetPropertyStr(ctx.get(), error, "stack");
            std::string stack;
            if (JS_IsString(trace)) {
                if (auto* text = JS_ToCString(ctx.get(), trace)) {
                    stack = text;
                    JS_FreeCString(ctx.get(), text);
                }
            }
            JS_FreeValue(ctx.get(), trace);
            JS_FreeValue(ctx.get(), error);
            throw ModuleError(detail, std::move(stack));
        }
    }
#endif
};
