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

#ifdef MGFX_CLI_EMBED_DLLS
#include <delayimp.h>
namespace fs = std::filesystem;
namespace {
fs::path dllDirectory;

fs::path extractResource(const wchar_t* id, const wchar_t* filename) {
    static const bool created = !dllDirectory.empty() && fs::create_directory(dllDirectory);
    if (!created) throw std::runtime_error("Cannot create runtime DLL directory");
    auto data = resource(id);
    auto path = dllDirectory / filename;
    std::ofstream out(path, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.close();
    return path;
}

HMODULE loadDll(const wchar_t* id, const wchar_t* filename) {
    auto path = extractResource(id, filename);
    auto module = LoadLibraryExW(path.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) {
        const auto error = GetLastError();
        throw std::runtime_error("Cannot load " + path.filename().string() +
                                 " (Windows error " + std::to_string(error) + ")");
    }
    return module;
}

FARPROC WINAPI delayLoad(unsigned event, PDelayLoadInfo info) {
    if (event != dliNotePreLoadLibrary) return nullptr;
    try {
#ifdef MGFX_CLI_EMBED_MPV
        if (_stricmp(info->szDll, "libmpv-2.dll") == 0) {
            static const auto mpv = [] {
#ifdef MGFX_CLI_EMBED_VULKAN
                // LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR resolves libmpv's imports here.
                extractResource(L"VULKAN_LICENSE", L"VulkanRT-License.txt");
                extractResource(L"VULKAN_LOADER", L"vulkan-1.dll");
#endif
                return loadDll(L"MPV", L"libmpv-2.dll");
            }();
            return reinterpret_cast<FARPROC>(mpv);
        }
#endif
#ifdef MGFX_HAS_WEBGL
        bool egl = _stricmp(info->szDll, "libEGL.dll") == 0;
        if (egl || _stricmp(info->szDll, "libGLESv2.dll") == 0) {
            // EGL needs GLES even if the script hasn't called a GL function yet.
            static const auto gles = loadDll(L"LIBGLESV2", L"libGLESv2.dll");
            static const auto display = loadDll(L"LIBEGL", L"libEGL.dll");
            return reinterpret_cast<FARPROC>(egl ? display : gles);
        }
#endif
        return nullptr;
    } catch (const std::exception& e) {
        // Returning null here would let delayimp search for a different DLL.
        mgfx_cli::report("runtime", std::string("DLL initialization failed: ") + e.what());
        std::exit(EXIT_FAILURE);
    }
}
} // namespace

void setDllDirectory(const fs::path& directory) {
    dllDirectory = directory / "dlls";
}

bool hasDllDirectory() {
    return !dllDirectory.empty();
}

extern "C" const PfnDliHook __pfnDliNotifyHook2 = delayLoad;
#endif
