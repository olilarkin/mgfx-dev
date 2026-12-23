# Windows ARM64 Support

MGFX supports building for Windows ARM64 (aarch64) with Skia Graphite and Dawn.

## Requirements

- Windows 11 ARM64
- Visual Studio 2022 or Clang/LLVM for Windows ARM64
- CMake 3.25+, Ninja and ccache for the release preset
- A C++20 standard library with `std::format` and `std::span`
- Git with the [required submodules](../README.md#building) initialized

## Building

### Using Local Skia Build

If you have a local Skia build from [skia-builder](https://github.com/olilarkin/skia-builder):

```bash
cmake --preset release -DSKIA_LOCAL_DIR="C:/path/to/skia-builder/build"
cmake --build --preset release
```

### Using Pre-built Skia (GitHub Releases)

The fetch script constructs an ARM64 archive name, but the pinned Windows
hashes in [FetchSkia.cmake](../cmake/FetchSkia.cmake) cover x64 only.
Check that the selected release contains the ARM64 archive or use the local
build above. From a fresh build directory with no cached `SKIA_LOCAL_DIR`, run

```bash
cmake --preset release
cmake --build --preset release
```

## Build Options

| Option | Description |
|--------|-------------|
| `SKIA_LOCAL_DIR` | Path to local Skia build directory (skips download) |
| `CMAKE_MSVC_RUNTIME_LIBRARY` | Match the CRT in the Skia archive. The project defaults to a static CRT. |

## Architecture Detection

For Graphite, `CMAKE_SYSTEM_PROCESSOR` matching `ARM64` or `aarch64` selects
`skia-build-win-arm64-gpu-release.zip`. Other Windows processors select
`skia-build-win-x64-gpu-release.zip`. Debug archives use `-debug.zip`
in place of `-release.zip`.

## Dawn/D3D12 Dependencies

Windows ARM64 builds with Graphite require additional D3D12 libraries:
- `dxguid.lib` - DirectX GUIDs
- `d3d12.lib` - Direct3D 12
- `dxgi.lib` - DirectX Graphics Infrastructure

These are automatically linked by `FetchSkia.cmake`.

## Known Issues

### Virtual Machines

Dawn's D3D12 backend may not work correctly in virtual machines:

- **Parallels Desktop**: D3D12 shader compilation crashes due to incomplete GPU emulation
- **VMware/UTM**: May have similar issues depending on GPU passthrough support

**Workaround**: Test on native Windows ARM64 hardware (Surface Pro X, Lenovo ThinkPad X13s, etc.)

### CRT mismatch

The project defaults to `/MT` in Release and `/MTd` in Debug. Mixing
different runtime libraries can produce this linker diagnostic.

```
lld-link: error: /failifmismatch: mismatch detected for 'RuntimeLibrary'
```

When using a DLL runtime (`/MD` or `/MDd`), set the corresponding
`CMAKE_MSVC_RUNTIME_LIBRARY` value containing `DLL`. The fetcher selects
the `gpu-md` variant. Ensure locally supplied libraries use the same CRT.

## Skia Archive Naming

The build system supports multiple naming conventions for Skia archives:

| Convention | Example |
|------------|---------|
| New (preferred) | `win-arm64-gpu/lib/Release/` |
| Old with arch subdir | `win-gpu/lib/Release/arm64/` |
| Old without arch | `win-gpu/lib/Release/` |

This allows compatibility with both old and new Skia builds.
