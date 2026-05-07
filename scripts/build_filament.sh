#!/usr/bin/env bash
#
# build_filament.sh — Build Google Filament out-of-tree for MGFX prototype integration.
#
# Builds modules/filament/ into ../mgfx-cache/filament-install/<platform>/, mirroring
# the Skia FetchContent caching pattern (see cmake/FetchSkia.cmake:13-22). The cache lives
# next to the worktree so it can be shared across multiple MGFX worktrees.
#
# Outputs:
#   ../mgfx-cache/filament-install/<platform>/
#     include/      Filament public headers
#     lib/<arch>/   libfilament.a, libbackend.a, libgltfio.a, etc.
#     bin/          matc, cmgen (host tools, optional)
#
# Usage:
#   ./scripts/build_filament.sh                 # release build for current platform
#   ./scripts/build_filament.sh debug           # debug build
#   ./scripts/build_filament.sh release clean   # wipe install dir and rebuild
#
# Re-running with no source changes is fast (cmake/ninja incremental).
#
# To rebase Filament fork on upstream:
#   cd modules/filament
#   git fetch upstream
#   git rebase upstream/main
#   git push origin mgfx-shared-device --force-with-lease

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MGFX_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
FILAMENT_SRC="$MGFX_ROOT/modules/filament"
CACHE_ROOT="$(cd "$MGFX_ROOT/.." && pwd)/mgfx-cache"

BUILD_TYPE="${1:-release}"
ACTION="${2:-}"

case "$BUILD_TYPE" in
  release|Release) CMAKE_BUILD_TYPE="Release" ;;
  debug|Debug)     CMAKE_BUILD_TYPE="Debug" ;;
  *) echo "Unknown build type: $BUILD_TYPE (use release or debug)" >&2; exit 1 ;;
esac

# Detect platform
case "$(uname -s)" in
  Darwin) PLATFORM="mac" ;;
  Linux)  PLATFORM="linux" ;;
  MINGW*|MSYS*|CYGWIN*) PLATFORM="win" ;;
  *) echo "Unsupported platform: $(uname -s)" >&2; exit 1 ;;
esac

BUILD_DIR="$CACHE_ROOT/filament-build/$PLATFORM-$BUILD_TYPE"
INSTALL_DIR="$CACHE_ROOT/filament-install/$PLATFORM"

if [ ! -d "$FILAMENT_SRC/.git" ] && [ ! -f "$FILAMENT_SRC/.git" ]; then
  echo "ERROR: Filament submodule not initialized at $FILAMENT_SRC" >&2
  echo "Run: git submodule update --init --recursive modules/filament" >&2
  exit 1
fi

# Initialize Filament's own submodules (Dawn, glslang, etc.) if not yet pulled
if [ ! -d "$FILAMENT_SRC/third_party/dawn" ] || [ -z "$(ls -A "$FILAMENT_SRC/third_party/dawn" 2>/dev/null)" ]; then
  echo "Initializing Filament third-party submodules (this may take a while — Dawn alone is large)..."
  git -C "$FILAMENT_SRC" submodule update --init --recursive
fi

if [ "$ACTION" = "clean" ]; then
  echo "Wiping $BUILD_DIR and $INSTALL_DIR"
  rm -rf "$BUILD_DIR" "$INSTALL_DIR"
fi

mkdir -p "$BUILD_DIR" "$INSTALL_DIR"

# Filament's CMake flags — disable backends we don't use; keep WebGPU + Metal (Metal is fallback if
# WebGPU sharing fails for any reason, useful for diagnosis).
# Disable samples, Java, MSAN, etc.
COMMON_FLAGS=(
  "-DCMAKE_BUILD_TYPE=$CMAKE_BUILD_TYPE"
  "-DCMAKE_INSTALL_PREFIX=$INSTALL_DIR"
  "-DFILAMENT_SUPPORTS_WEBGPU=ON"
  "-DFILAMENT_SUPPORTS_VULKAN=OFF"
  "-DFILAMENT_SUPPORTS_OPENGL=OFF"
  "-DFILAMENT_SKIP_SAMPLES=ON"
  "-DFILAMENT_SKIP_SDL2=ON"
  "-DFILAMENT_ENABLE_JAVA=OFF"
  "-DFILAMENT_USE_EXTERNAL_GLES3=OFF"
  "-DFILAMENT_BUILD_TESTING=OFF"
  "-DCMAKE_POSITION_INDEPENDENT_CODE=ON"
)

if [ "$PLATFORM" = "mac" ]; then
  # Match MGFX's deployment target (TODO: read from MGFX top-level CMakeLists if it sets one)
  COMMON_FLAGS+=("-DCMAKE_OSX_DEPLOYMENT_TARGET=12.0")
  COMMON_FLAGS+=("-DFILAMENT_SUPPORTS_METAL=ON")  # Metal kept as diagnostic fallback
fi

# Prefer ninja if available (much faster for Filament's many targets)
if command -v ninja >/dev/null 2>&1; then
  GENERATOR=(-G Ninja)
else
  GENERATOR=()
fi

# Use ccache if available (matches MGFX top-level's ccache usage)
if command -v ccache >/dev/null 2>&1; then
  COMMON_FLAGS+=("-DCMAKE_C_COMPILER_LAUNCHER=ccache")
  COMMON_FLAGS+=("-DCMAKE_CXX_COMPILER_LAUNCHER=ccache")
fi

echo "==> Configuring Filament ($CMAKE_BUILD_TYPE) at $BUILD_DIR"
echo "    Install dir: $INSTALL_DIR"
cmake -S "$FILAMENT_SRC" -B "$BUILD_DIR" "${GENERATOR[@]}" "${COMMON_FLAGS[@]}"

echo "==> Building Filament (this is the slow part — go make a coffee)"
cmake --build "$BUILD_DIR" --parallel

echo "==> Installing to $INSTALL_DIR"
cmake --install "$BUILD_DIR"

echo ""
echo "Filament build complete."
echo "  Headers : $INSTALL_DIR/include"
echo "  Libs    : $INSTALL_DIR/lib"
echo ""
echo "Configure MGFX with:  cmake --preset release -DMGFX_ENABLE_FILAMENT=ON"
