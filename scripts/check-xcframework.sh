#!/bin/bash
# check-xcframework.sh - Check that every slice of MGFX.xcframework is usable
#
# Usage: check-xcframework.sh [path/to/MGFX.xcframework]   (default: build/MGFX.xcframework)
#
# Compiles and links a small program against each slice, using only the headers
# in the framework. It is not run. This finds missing headers and libraries,
# which do not make build-xcframework.sh fail.

set -e

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
XCFRAMEWORK="${1:-$PROJECT_ROOT/build/MGFX.xcframework}"
WORK_DIR="$(mktemp -d)"
trap 'rm -rf "$WORK_DIR"' EXIT

cat > "$WORK_DIR/main.cpp" <<'EOF'
#include <mgfx/mgfx.h>
#include <mgfx/mgfx_canvas.h>
#include <mgfx/mgfx_context.h>
#include <webgpu/webgpu.h>

int main() {
    auto context = mgfx::Context::Create();
    context->run();
    return wgpuCreateInstance(nullptr) == nullptr;
}
EOF

# Keep these in step with docs/XCFRAMEWORK_INTEGRATION.md
COMMON="AudioToolbox AVFoundation CoreFoundation CoreGraphics CoreHaptics CoreText CoreVideo Foundation GameController IOSurface Metal QuartzCore"
MACOS="$COMMON AppKit Carbon CoreAudio CoreMedia CoreServices ForceFeedback IOKit UniformTypeIdentifiers WebKit"
VISIONOS="$COMMON CoreMotion UIKit"
IOS="$VISIONOS CoreBluetooth OpenGLES"

# check_slice <slice> <sdk> <target> <frameworks>
check_slice() {
    local dir="$XCFRAMEWORK/$1" flags=() framework
    for framework in $4; do
        flags+=(-framework "$framework")
    done
    xcrun --sdk "$2" clang++ -std=c++20 -target "$3" -I"$dir/Headers" \
        "$WORK_DIR/main.cpp" "$dir/libmgfx.a" "${flags[@]}" -o "$WORK_DIR/$1"
}

SLICES=()
PIDS=()
start() {
    check_slice "$@" > "$WORK_DIR/$1.log" 2>&1 &
    SLICES+=("$1")
    PIDS+=($!)
}

start macos-arm64 macosx arm64-apple-macos15.0 "$MACOS"
start ios-arm64 iphoneos arm64-apple-ios16.4 "$IOS"
start ios-arm64-simulator iphonesimulator arm64-apple-ios16.4-simulator "$IOS"
start xros-arm64 xros arm64-apple-xros1.0 "$VISIONOS"
start xros-arm64-simulator xrsimulator arm64-apple-xros1.0-simulator "$VISIONOS"

FAILED=0
for i in "${!SLICES[@]}"; do
    if wait "${PIDS[$i]}"; then
        echo "[OK] ${SLICES[$i]}"
    else
        echo "[FAILED] ${SLICES[$i]}"
        FAILED=1
    fi
    cat "$WORK_DIR/${SLICES[$i]}.log"
done
exit $FAILED
