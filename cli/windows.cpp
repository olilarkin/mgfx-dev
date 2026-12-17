#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include "diagnostics.h"
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span>
#include <stdexcept>

namespace {
std::span<const char> resource(const wchar_t* name) {
    auto info = FindResourceW(nullptr, name, MAKEINTRESOURCEW(10)); // RT_RCDATA
    auto handle = info ? LoadResource(nullptr, info) : nullptr;
    auto data = handle ? static_cast<const char*>(LockResource(handle)) : nullptr;
    if (!data) throw std::runtime_error("Missing embedded Windows resource");
    return {data, SizeofResource(nullptr, info)};
}
} // namespace

#ifdef MGFX_CLI_ICU
// The Windows Skia archive puts SkLoadICU in a separate object. Supply
// that entry point here so the archive's file-based loader is never linked.
// The bundled ICU exports these unversioned C functions without headers.
extern "C" void udata_setCommonData(const void*, int32_t*);
extern "C" void udata_setFileAccess(int32_t, int32_t*);

bool SkLoadICU() {
    static const bool loaded = [] {
        auto data = resource(L"ICU_DATA");
        // ICU requires aligned data. PE resources guarantee only DWORD alignment.
        const void* bytes = data.data();
        if (reinterpret_cast<uintptr_t>(bytes) % 16) {
            static const std::unique_ptr<void, decltype(&_aligned_free)> aligned(
                _aligned_malloc(data.size(), 16), _aligned_free);
            if (!aligned) return false;
            bytes = std::memcpy(aligned.get(), bytes, data.size());
        }
        int32_t status = 0;
        udata_setCommonData(bytes, &status);
        udata_setFileAccess(1 /* UDATA_ONLY_PACKAGES */, &status);
        return status <= 0;
    }();
    return loaded;
}
#endif

#ifdef MGFX_HAS_WEBGL
#include <delayimp.h>
namespace fs = std::filesystem;
namespace {
fs::path angleDirectory;

HMODULE loadAngle(const wchar_t* id, const wchar_t* filename) {
    auto data = resource(id);
    auto path = angleDirectory / filename;
    std::ofstream out(path, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.close();
    auto module = LoadLibraryExW(path.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) throw std::runtime_error("Cannot load ANGLE DLL (Windows error " +
                                          std::to_string(GetLastError()) + ")");
    return module;
}

FARPROC WINAPI delayLoad(unsigned event, PDelayLoadInfo info) {
    if (event != dliNotePreLoadLibrary) return nullptr;
    bool egl = _stricmp(info->szDll, "libEGL.dll") == 0;
    if (!egl && _stricmp(info->szDll, "libGLESv2.dll") != 0) return nullptr;
    try {
        // EGL needs GLES even if the script hasn't called a GL function yet.
        static const auto gles = [] {
            if (angleDirectory.empty() || !fs::create_directory(angleDirectory))
                throw std::runtime_error("Cannot create ANGLE directory");
            return loadAngle(L"LIBGLESV2", L"libGLESv2.dll");
        }();
        static const auto display = loadAngle(L"LIBEGL", L"libEGL.dll");
        return reinterpret_cast<FARPROC>(egl ? display : gles);
    } catch (const std::exception& e) {
        // Returning null here would let delayimp search for a different DLL.
        mgfx_cli::report("runtime", std::string("WebGL initialization failed: ") + e.what());
        std::exit(EXIT_FAILURE);
    }
}
} // namespace

void setAngleDirectory(const fs::path& directory) {
    angleDirectory = directory / "angle";
}

extern "C" const PfnDliHook __pfnDliNotifyHook2 = delayLoad;
#endif
