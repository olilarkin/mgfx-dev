#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
BUILD_DIR="$ROOT_DIR/build/ios-swiftui"
CCACHE_ARGS=()
if command -v ccache >/dev/null 2>&1; then
  CCACHE_ARGS=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
fi
cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -G Ninja "${CCACHE_ARGS[@]}" \
  -DCMAKE_TOOLCHAIN_FILE="$ROOT_DIR/cmake/toolchains/ios.cmake" \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=26.0 \
  "-DCMAKE_Swift_FLAGS=-target arm64-apple-ios26.0 -module-cache-path \"$BUILD_DIR/swift-module-cache\"" \
  -DFETCHCONTENT_BASE_DIR="$ROOT_DIR/../mgfx-cache/ios" \
  -DFETCHCONTENT_UPDATES_DISCONNECTED=ON -DMGFX_BUILD_SWIFTUI_DEMO=ON
cmake --build "$BUILD_DIR" --target swiftui_glass_demo
python3 "$ROOT_DIR/examples/swiftui_glass/script/install_ios.py" \
  "$BUILD_DIR/examples/swiftui_glass/swiftui_glass_demo.app" "$@"
