# Windows ARM64 Support

MGFX supports building for Windows ARM64 (aarch64) with Skia Graphite and Dawn.

## Requirements

- Windows 11 ARM64
- Visual Studio 2022 or Clang/LLVM for Windows ARM64
- CMake 3.20+
- Ninja build system

## Building

### Using Local Skia Build

If you have a local Skia build from [skia-builder](https://github.com/olilarkin/skia-builder):

```bash
cmake --preset release \
    -DSKIA_LOCAL_DIR="C:/path/to/skia-builder/build" \
    -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build --preset release
```

### Using Pre-built Skia (GitHub Releases)

Once ARM64 releases are available:

```bash
cmake --preset release -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build --preset release
```

## Build Options

| Option | Description |
|--------|-------------|
| `SKIA_LOCAL_DIR` | Path to local Skia build directory (skips download) |
| `CMAKE_MSVC_RUNTIME_LIBRARY` | Set to `MultiThreaded` for static CRT (required for Skia) |

## Architecture Detection

The build system automatically detects Windows ARM64 via `CMAKE_SYSTEM_PROCESSOR`:
- `ARM64` or `aarch64` → Downloads/uses `skia-build-win-arm64-gpu.zip`
- Otherwise → Downloads/uses `skia-build-win-x64-gpu.zip`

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

### Static CRT Requirement

Skia is built with static CRT (`/MT`). MGFX must also use static CRT to avoid linker errors:

```
lld-link: error: /failifmismatch: mismatch detected for 'RuntimeLibrary'
```

Always pass `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` when configuring.

## Skia Archive Naming

The build system supports multiple naming conventions for Skia archives:

| Convention | Example |
|------------|---------|
| New (preferred) | `win-arm64-gpu/lib/Release/` |
| Old with arch subdir | `win-gpu/lib/Release/arm64/` |
| Old without arch | `win-gpu/lib/Release/` |

This allows compatibility with both old and new Skia builds.
