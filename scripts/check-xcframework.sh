#!/bin/bash
# check-xcframework.sh - Check that every slice of MGFX.xcframework is usable
#
# Usage: check-xcframework.sh [--partial] [path/to/MGFX.xcframework]   (default: build/MGFX.xcframework)
#
# Compiles and links a small program against each slice, using only the headers
# in the framework. It is not run. This finds missing headers and libraries,
# which do not make build-xcframework.sh fail.

set -e

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PARTIAL=false
if [ "$1" = --partial ]; then
    PARTIAL=true
    shift
fi
XCFRAMEWORK="${1:-$PROJECT_ROOT/build/MGFX.xcframework}"
WORK_DIR="$(mktemp -d)"
trap 'rm -rf "$WORK_DIR"' EXIT

cat > "$WORK_DIR/main.cpp" <<'EOF'
#include <mgfx/mgfx_js.h>  // Feature-guarded header first
#include <mgfx/mgfx.h>
#include <TargetConditionals.h>
#include <mgfx/mgfx_canvas.h>
#include <mgfx/mgfx_context.h>
#include <webgpu/webgpu.h>

#if !defined(MGFX_HAS_GRAPHITE) || !defined(MGFX_HAS_JS)
#error Missing XCFramework features
#endif
static_assert(sizeof(mgfx::JsContext) > 0);
#if TARGET_OS_OSX
static_assert(sizeof(mgfx::Config::enableImGui) == sizeof(bool));
#elif defined(MGFX_HAS_IMGUI)
#error Unexpected ImGui layout on mobile
#endif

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

# Use separate logs and outputs for each architecture in a universal slice.
SLICES=()
PIDS=()
check_slice() {
    local slice="$1" sdk="$2" target="$3" flags=() framework arch name
    local dir="$XCFRAMEWORK/$slice"
    if [ "$PARTIAL" = true ] && [ ! -d "$dir" ]; then return; fi
    for framework in $4; do
        flags+=(-framework "$framework")
    done
    shift 4
    for arch in "$@"; do
        name="$slice-$arch"
        xcrun --sdk "$sdk" clang++ -std=c++20 -target "$arch-apple-$target" \
            -I"$dir/Headers" "$WORK_DIR/main.cpp" "$dir/libmgfx.a" "${flags[@]}" \
            -o "$WORK_DIR/$name" > "$WORK_DIR/$name.log" 2>&1 &
        SLICES+=("$name")
        PIDS+=($!)
    done
}

if [ -d "$XCFRAMEWORK/macos-arm64" ]; then
    check_slice macos-arm64 macosx macos15.0 "$MACOS" arm64
else
    check_slice macos-arm64_x86_64 macosx macos15.0 "$MACOS" arm64 x86_64
fi
check_slice ios-arm64 iphoneos ios16.4 "$IOS" arm64
check_slice ios-arm64_x86_64-simulator iphonesimulator ios16.4-simulator "$IOS" arm64 x86_64
check_slice xros-arm64 xros xros1.0 "$VISIONOS" arm64
check_slice xros-arm64-simulator xrsimulator xros1.0-simulator "$VISIONOS" arm64

if [ "${#PIDS[@]}" = 0 ]; then
    echo "No supported slices found in $XCFRAMEWORK" >&2
    exit 1
fi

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
