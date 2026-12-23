#pragma once

#include <windows.h>
#include <span>
#include <stdexcept>

namespace mgfx_cli {
inline std::span<const char> resource(const wchar_t* name) {
    auto info = FindResourceW(nullptr, name, MAKEINTRESOURCEW(10)); // RT_RCDATA
    auto handle = info ? LoadResource(nullptr, info) : nullptr;
    auto data = handle ? static_cast<const char*>(LockResource(handle)) : nullptr;
    if (!data) throw std::runtime_error("Missing embedded Windows resource");
    return {data, SizeofResource(nullptr, info)};
}
} // namespace mgfx_cli
