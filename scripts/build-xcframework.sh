#!/bin/bash
# build-xcframework.sh - Build MGFX XCFramework for Apple platforms
#
# This script builds MGFX as a static library for:
# - macOS (arm64 + x86_64 universal)
# - iOS (arm64)
# - iOS Simulator (arm64 + x86_64)
# - visionOS (arm64)
# - visionOS Simulator (arm64)
#
# Output: MGFX.xcframework
#
# Options:
#   --arm64         Build ARM64 only for macOS (faster, smaller)
#   --local-skia    Use local skia-builder instead of downloading
#   --macos-only    Build macOS only (skip iOS/visionOS)
#   --ios-only      Build iOS only (skip macOS/visionOS)
#   --visionos-only Build visionOS only (skip macOS/iOS)
#   --no-visionos   Skip visionOS builds
#   --zip           Create distribution zip with checksum
#   --v8            Use V8 for JavaScript in the macOS slice (see below)
#   --v8-dir=DIR    The same, with the V8 in DIR (include/ and libv8_monolith.a)
#                   in place of the one this script downloads
#
# V8: the static library that olilarkin/v8-builder publishes is downloaded to
# build/v8-prebuilt/ and merged into libmgfx.a. There is one for macOS only,
# so the iOS and visionOS slices keep QuickJS. A V8 build has a folder of its
# own (build/<preset>-v8), beside the QuickJS one.

set -e

# Parse arguments
BUILD_ARM64_ONLY=false
USE_LOCAL_SKIA=false
MACOS_ONLY=false
IOS_ONLY=false
VISIONOS_ONLY=false
SKIP_VISIONOS=false
CREATE_ZIP=false
USE_V8=false
V8_DIR=""
for arg in "$@"; do
    case $arg in
        --arm64)
            BUILD_ARM64_ONLY=true
            ;;
        --local-skia)
            USE_LOCAL_SKIA=true
            ;;
        --macos-only)
            MACOS_ONLY=true
            ;;
        --ios-only)
            IOS_ONLY=true
            ;;
        --visionos-only)
            VISIONOS_ONLY=true
            ;;
        --no-visionos)
            SKIP_VISIONOS=true
            ;;
        --zip)
            CREATE_ZIP=true
            ;;
        --v8)
            USE_V8=true
            ;;
        --v8-dir=*)
            USE_V8=true
            V8_DIR="${arg#*=}"
            ;;
    esac
done

# The V8 that --v8 downloads: a release of olilarkin/v8-builder and the
# SHA-256 of its two macOS archives.
V8_RELEASE="v14.5.201.7-1"
V8_SHA256_ARM64="673f8cc1ac59ca65a5e679a95365cf52257e3998c7335567ccddd65bdfd59be3"
V8_SHA256_X64="d00f48e369f67b5d4eeacce419676ae18d984ae0737c62fa5d577c7ac01867ed"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_ROOT/build"
STAGING_DIR="$BUILD_DIR/xcframework-staging"
OUTPUT_DIR="$BUILD_DIR"
LOCAL_SKIA_DIR="$PROJECT_ROOT/../skia-builder/build"
SKIA_CACHE_DIR="${FETCHCONTENT_SOURCE_DIR_SKIA_PREBUILT:-$HOME/Dev/fetchcontent-cache/skia_prebuilt-src}"

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

log_info() {
    echo -e "${GREEN}[INFO]${NC} $1"
}

log_warn() {
    echo -e "${YELLOW}[WARN]${NC} $1"
}

log_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

# True for the presets whose slice gets V8
uses_v8() {
    [ "$USE_V8" = true ] && [[ "$1" == macos-* ]]
}

# The folder a preset is built in
build_dir_for() {
    if uses_v8 "$1"; then
        echo "$BUILD_DIR/$1-v8"
    else
        echo "$BUILD_DIR/$1"
    fi
}

# Downloads one macOS archive of V8 and unpacks it: fetch_v8 <arm64|x64> <sha256> <folder>
fetch_v8() {
    local arch="$1" sha="$2" dest="$3"
    local name="v8_macOS_${arch}.tar.xz"
    if [ -f "$dest/libv8_monolith.a" ] && [ -f "$dest/include/v8.h" ]; then
        return
    fi
    rm -rf "$dest"
    mkdir -p "$dest"
    log_info "Downloading $name ($V8_RELEASE)..."
    curl -fL --retry 3 -o "$dest/$name" \
        "https://github.com/olilarkin/v8-builder/releases/download/$V8_RELEASE/$name"
    local got
    got=$(shasum -a 256 "$dest/$name" | cut -d' ' -f1)
    if [ "$got" != "$sha" ]; then
        log_error "$name: SHA-256 is $got, expected $sha"
        rm -rf "$dest"
        exit 1
    fi
    tar -xf "$dest/$name" -C "$dest"
    rm "$dest/$name"
}

# Leaves the V8 for the macOS slice in $V8_DIR
prepare_v8() {
    if ! grep -q JSENGINE_V8_DIR "$PROJECT_ROOT/modules/jsengine/CMakeLists.txt"; then
        log_error "--v8 needs a jsengine that has JSENGINE_V8_DIR: update modules/jsengine"
        exit 1
    fi
    if [ -n "$V8_DIR" ]; then
        V8_DIR="$(cd "$V8_DIR" && pwd)"
    else
        local root="$BUILD_DIR/v8-prebuilt/$V8_RELEASE"
        fetch_v8 arm64 "$V8_SHA256_ARM64" "$root/arm64"
        V8_DIR="$root/arm64"
        if [ "$BUILD_ARM64_ONLY" != true ]; then
            # The universal build needs a universal V8
            fetch_v8 x64 "$V8_SHA256_X64" "$root/x64"
            if [ ! -f "$root/universal/libv8_monolith.a" ]; then
                rm -rf "$root/universal"
                mkdir -p "$root/universal"
                cp -R "$root/arm64/include" "$root/universal/include"
                cp "$root/arm64"/gn-args_*.txt "$root/universal/"
                lipo -create "$root/arm64/libv8_monolith.a" "$root/x64/libv8_monolith.a" \
                    -output "$root/universal/libv8_monolith.a"
            fi
            V8_DIR="$root/universal"
        fi
    fi
    if [ ! -f "$V8_DIR/libv8_monolith.a" ] || [ ! -f "$V8_DIR/include/v8.h" ]; then
        log_error "No V8 in $V8_DIR (include/v8.h and libv8_monolith.a)"
        exit 1
    fi
    log_info "V8: $V8_DIR ($(lipo -archs "$V8_DIR/libv8_monolith.a"))"
}

# Clean previous builds
log_info "Cleaning previous XCFramework builds..."
rm -rf "$STAGING_DIR"
rm -rf "$OUTPUT_DIR/MGFX.xcframework"
mkdir -p "$STAGING_DIR"

# Determine preset suffix for local Skia builds
PRESET_SUFFIX=""
if [ "$USE_LOCAL_SKIA" = true ]; then
    PRESET_SUFFIX="-local"
    log_info "Using local skia-builder (--local-skia flag set)"
fi

# Platform configurations: "preset:output-slice-name:skia-arch-subdir"
# skia-arch-subdir is used to find the correct Skia libraries (e.g., device-arm64, simulator-x86_64)
PLATFORMS=()

# Add macOS platforms (unless --ios-only or --visionos-only)
if [ "$IOS_ONLY" != true ] && [ "$VISIONOS_ONLY" != true ]; then
    if [ "$BUILD_ARM64_ONLY" = true ]; then
        log_info "Building macOS ARM64 only (--arm64 flag set)"
        PLATFORMS+=("macos-arm64-release:macos-arm64:")
    else
        PLATFORMS+=("macos-universal-release:macos-arm64_x86_64:")
    fi
fi

# Add iOS platforms (unless --macos-only or --visionos-only)
if [ "$MACOS_ONLY" != true ] && [ "$VISIONOS_ONLY" != true ]; then
    PLATFORMS+=("ios-release${PRESET_SUFFIX}:ios-arm64:device-arm64")
    PLATFORMS+=("ios-simulator-release${PRESET_SUFFIX}:ios-x86_64-simulator:simulator-x86_64")
fi

# Add visionOS platforms (unless --macos-only, --ios-only, or --no-visionos)
if [ "$MACOS_ONLY" != true ] && [ "$IOS_ONLY" != true ] && [ "$SKIP_VISIONOS" != true ]; then
    PLATFORMS+=("visionos-release${PRESET_SUFFIX}:visionos-arm64:device-arm64")
    PLATFORMS+=("visionos-simulator-release${PRESET_SUFFIX}:visionos-arm64-simulator:simulator-arm64")
fi

log_info "Building platforms: ${PLATFORMS[*]}"

if [ "$USE_V8" = true ]; then
    HAS_MACOS=false
    for config in "${PLATFORMS[@]}"; do
        if uses_v8 "${config%%:*}"; then
            HAS_MACOS=true
        else
            log_warn "V8 is for macOS only: ${config%%:*} keeps QuickJS"
        fi
    done
    if [ "$HAS_MACOS" = true ]; then
        prepare_v8
    fi
fi

# Helper to parse config: "preset:slice-name:skia-arch"
parse_config() {
    local config="$1"
    IFS=':' read -r PRESET SLICE_NAME SKIA_ARCH_SUBDIR <<< "$config"
}

# Build each platform
for config in "${PLATFORMS[@]}"; do
    parse_config "$config"

    PRESET_BUILD_DIR="$(build_dir_for "$PRESET")"
    PRESET_CMAKE_ARGS=()
    if uses_v8 "$PRESET"; then
        PRESET_CMAKE_ARGS+=(-DMGFX_ENABLE_JS_V8=ON "-DJSENGINE_V8_DIR=$V8_DIR")
    fi

    log_info "Building $PRESET in $PRESET_BUILD_DIR..."

    # Configure
    if ! cmake --preset "$PRESET" -S "$PROJECT_ROOT" -B "$PRESET_BUILD_DIR" "${PRESET_CMAKE_ARGS[@]}" 2>&1; then
        log_error "Failed to configure $PRESET"
        exit 1
    fi

    # Build
    if ! cmake --build "$PRESET_BUILD_DIR" 2>&1; then
        log_error "Failed to build $PRESET"
        exit 1
    fi

    # Install to staging directory
    INSTALL_PREFIX="$STAGING_DIR/$SLICE_NAME"
    log_info "Installing $PRESET to $INSTALL_PREFIX..."
    cmake --install "$PRESET_BUILD_DIR" --prefix "$INSTALL_PREFIX"

    log_info "Completed $PRESET"
done

# Merge all static libraries into one fat library per platform
log_info "Merging static libraries..."
for config in "${PLATFORMS[@]}"; do
    parse_config "$config"
    SLICE_DIR="$STAGING_DIR/$SLICE_NAME"
    PRESET_BUILD_DIR="$(build_dir_for "$PRESET")"

    # Determine if this is an iOS or visionOS build
    IS_IOS=false
    IS_VISIONOS=false
    if [[ "$PRESET" == ios-* ]]; then
        IS_IOS=true
    elif [[ "$PRESET" == visionos-* ]]; then
        IS_VISIONOS=true
    fi

    # Collect all static libraries to merge
    LIBS_TO_MERGE=(
        "$SLICE_DIR/lib/libmgfx.a"
        "$PRESET_BUILD_DIR/modules/SDL/libSDL3.a"
        "$PRESET_BUILD_DIR/modules/sdl3webgpu/libsdl3webgpu.a"
    )

    # Add jsengine and quickjs (if JS is enabled)
    if [ -f "$PRESET_BUILD_DIR/modules/jsengine/libjsengine.a" ]; then
        LIBS_TO_MERGE+=("$PRESET_BUILD_DIR/modules/jsengine/libjsengine.a")
    fi
    if [ -f "$PRESET_BUILD_DIR/modules/jsengine/third_party/quickjs-ng/libqjs.a" ]; then
        LIBS_TO_MERGE+=("$PRESET_BUILD_DIR/modules/jsengine/third_party/quickjs-ng/libqjs.a")
    fi
    if uses_v8 "$PRESET"; then
        LIBS_TO_MERGE+=("$V8_DIR/libv8_monolith.a")
    fi

    # Add imgui only for macOS (disabled for iOS/visionOS)
    if [ "$IS_IOS" = false ] && [ "$IS_VISIONOS" = false ] && [ -f "$PRESET_BUILD_DIR/libimgui.a" ]; then
        LIBS_TO_MERGE+=("$PRESET_BUILD_DIR/libimgui.a")
    fi

    # Find Skia libraries - use local skia-builder or downloaded via FetchContent
    # Note: FetchContent names are platform-specific: sk_ios_device_arm64_gpu_release-src
    # (FetchSkia.cmake), and skia_prebuilt_... before that
    SKIA_LIB_DIR=""
    if [ "$IS_IOS" = true ] && [ "$USE_LOCAL_SKIA" = true ] && [ -d "$LOCAL_SKIA_DIR/ios-gpu" ]; then
        SKIA_LIB_DIR="$LOCAL_SKIA_DIR"
    elif [ "$IS_VISIONOS" = true ] && [ "$USE_LOCAL_SKIA" = true ] && [ -d "$LOCAL_SKIA_DIR/visionos-gpu" ]; then
        SKIA_LIB_DIR="$LOCAL_SKIA_DIR"
    elif [ "$IS_IOS" = false ] && [ "$IS_VISIONOS" = false ] && [ -d "$SKIA_CACHE_DIR/mac-gpu" ]; then
        SKIA_LIB_DIR="$SKIA_CACHE_DIR"
    elif [ "$IS_IOS" = true ] && [ -d "$SKIA_CACHE_DIR/ios-gpu" ]; then
        SKIA_LIB_DIR="$SKIA_CACHE_DIR"
    elif [ "$IS_VISIONOS" = true ] && [ -d "$SKIA_CACHE_DIR/visionos-gpu" ]; then
        SKIA_LIB_DIR="$SKIA_CACHE_DIR"
    elif [ -d "$PRESET_BUILD_DIR/_deps/skia_prebuilt-src" ]; then
        SKIA_LIB_DIR="$PRESET_BUILD_DIR/_deps/skia_prebuilt-src"
    else
        # Try to find platform-specific FetchContent directory
        for dir in "$PRESET_BUILD_DIR/_deps/"sk_*-src "$PRESET_BUILD_DIR/_deps/"skia_prebuilt_*-src; do
            if [ -d "$dir" ]; then
                SKIA_LIB_DIR="$dir"
                break
            fi
        done
    fi
    if [ -z "$SKIA_LIB_DIR" ]; then
        log_error "Cannot find Skia libraries for $PRESET"
        exit 1
    fi

    # Determine Skia platform directory based on platform type and arch
    if [ "$IS_IOS" = true ]; then
        # iOS: use SKIA_ARCH_SUBDIR (device-arm64 or simulator-x86_64)
        SKIA_PLATFORM_DIR="$SKIA_LIB_DIR/ios-gpu/lib/Release/$SKIA_ARCH_SUBDIR"
    elif [ "$IS_VISIONOS" = true ]; then
        # visionOS: use SKIA_ARCH_SUBDIR (device-arm64 or simulator-arm64)
        SKIA_PLATFORM_DIR="$SKIA_LIB_DIR/visionos-gpu/lib/Release/$SKIA_ARCH_SUBDIR"
    else
        # macOS: universal libraries in mac-gpu/lib/Release
        SKIA_PLATFORM_DIR="$SKIA_LIB_DIR/mac-gpu/lib/Release"
    fi

    if [ ! -d "$SKIA_PLATFORM_DIR" ]; then
        log_error "Cannot find Skia platform directory: $SKIA_PLATFORM_DIR"
        exit 1
    fi
    log_info "Using Skia libraries from: $SKIA_PLATFORM_DIR"

    # Add Skia libraries (Dawn is needed for Graphite on all platforms)
    SKIA_LIBS="libskia.a libskshaper.a libskparagraph.a libskunicode_core.a libskunicode_icu.a libsvg.a libsksg.a libdawn_combined.a"
    for lib in $SKIA_LIBS; do
        if [ -f "$SKIA_PLATFORM_DIR/$lib" ]; then
            LIBS_TO_MERGE+=("$SKIA_PLATFORM_DIR/$lib")
        fi
    done

    log_info "Merging ${#LIBS_TO_MERGE[@]} libraries for $SLICE_NAME..."

    # Use libtool to merge all static libraries
    libtool -static -o "$SLICE_DIR/lib/libmgfx_all.a" "${LIBS_TO_MERGE[@]}"

    # Replace the original libmgfx.a with the merged one
    mv "$SLICE_DIR/lib/libmgfx_all.a" "$SLICE_DIR/lib/libmgfx.a"

    log_info "Merged library size (before strip): $(du -h "$SLICE_DIR/lib/libmgfx.a" | cut -f1)"

    # Extract target architecture only to avoid "binaries with multiple platforms" error
    # Check if the library is a fat binary and extract arm64 if needed
    ARCHS=$(lipo -archs "$SLICE_DIR/lib/libmgfx.a" 2>/dev/null || echo "")
    if [[ "$ARCHS" == *" "* ]]; then
        # Fat binary detected - extract arm64 only
        log_info "Fat binary detected ($ARCHS), extracting arm64 only..."
        lipo -thin arm64 "$SLICE_DIR/lib/libmgfx.a" -output "$SLICE_DIR/lib/libmgfx_arm64.a"
        mv "$SLICE_DIR/lib/libmgfx_arm64.a" "$SLICE_DIR/lib/libmgfx.a"
        log_info "Library size (after lipo thin): $(du -h "$SLICE_DIR/lib/libmgfx.a" | cut -f1)"
    fi

    # Fix platform tags for visionOS builds (prebuilt Skia libs may have IOS platform)
    if [ "$IS_VISIONOS" = true ]; then
        # Determine target platform: visionos for device, visionossim for simulator
        if [[ "$SLICE_NAME" == *"simulator"* ]]; then
            VISIONOS_PLATFORM="visionossim"
        else
            VISIONOS_PLATFORM="visionos"
        fi
        log_info "Fixing platform tags for visionOS (IOS -> $VISIONOS_PLATFORM)..."
        TEMP_AR_DIR=$(mktemp -d)
        pushd "$TEMP_AR_DIR" > /dev/null

        # Extract all object files
        ar -x "$SLICE_DIR/lib/libmgfx.a"

        # Fix platform tags in parallel (vtool -replace is safe even if already correct)
        find . -name '*.o' -print0 | xargs -0 -P "$(sysctl -n hw.ncpu)" -n 1 \
            sh -c 'vtool -set-build-version "'"$VISIONOS_PLATFORM"'" 1.0 1.0 -replace -output "$1.fixed" "$1" 2>/dev/null && mv "$1.fixed" "$1"' _

        # Recreate the archive
        rm -f "$SLICE_DIR/lib/libmgfx.a"
        ar -rcs "$SLICE_DIR/lib/libmgfx.a" *.o

        popd > /dev/null
        rm -rf "$TEMP_AR_DIR"
        log_info "Platform tags fixed for visionOS"
    fi

    # Strip debug symbols to reduce size
    strip -S "$SLICE_DIR/lib/libmgfx.a"

    log_info "Merged library size (after strip): $(du -h "$SLICE_DIR/lib/libmgfx.a" | cut -f1)"
done

# Copy minimal headers (only MGFX + WebGPU)
# After header refactoring, MGFX headers use forward declarations for Skia/SDL3
# Consumers must provide their own Skia headers to use Skia-returning methods
log_info "Copying minimal headers (mgfx + webgpu only)..."
for config in "${PLATFORMS[@]}"; do
    parse_config "$config"
    SLICE_DIR="$STAGING_DIR/$SLICE_NAME"
    INCLUDE_DIR="$SLICE_DIR/include"

    # Find webgpu header (check local skia-builder, then cache, then build dir)
    WEBGPU_HEADER=""
    if [ -f "$LOCAL_SKIA_DIR/include/dawn/webgpu.h" ]; then
        WEBGPU_HEADER="$LOCAL_SKIA_DIR/include/dawn/webgpu.h"
    elif [ -f "$SKIA_CACHE_DIR/include/dawn/webgpu.h" ]; then
        WEBGPU_HEADER="$SKIA_CACHE_DIR/include/dawn/webgpu.h"
    else
        # Search platform-specific FetchContent directories and mgfx-cache,
        # this slice's own build first
        for search_dir in "$(build_dir_for "$PRESET")"/_deps/sk_*-src \
                          "$BUILD_DIR"/*/_deps/sk_*-src "$BUILD_DIR"/*/_deps/skia_prebuilt*-src \
                          "$PROJECT_ROOT/../mgfx-cache"/*/sk_*-src "$PROJECT_ROOT/../mgfx-cache"/*/skia_prebuilt*-src; do
            if [ -f "$search_dir/include/dawn/webgpu.h" ]; then
                WEBGPU_HEADER="$search_dir/include/dawn/webgpu.h"
                break
            fi
        done
    fi
    if [ -z "$WEBGPU_HEADER" ]; then
        log_error "Cannot find webgpu.h header"
        exit 1
    fi

    # WebGPU header from Skia's bundled Dawn (fundamental to MGFX API)
    mkdir -p "$INCLUDE_DIR/webgpu"
    cp "$WEBGPU_HEADER" "$INCLUDE_DIR/webgpu/"
    log_info "Copied WebGPU header for $SLICE_NAME"

    # MGFX headers are already installed by cmake --install
    # Verify they exist
    if [ ! -d "$INCLUDE_DIR/mgfx" ]; then
        log_error "MGFX headers not found at $INCLUDE_DIR/mgfx"
        exit 1
    fi
    log_info "MGFX headers verified for $SLICE_NAME"

    # Report header sizes
    MGFX_SIZE=$(du -sh "$INCLUDE_DIR/mgfx" 2>/dev/null | cut -f1)
    WEBGPU_SIZE=$(du -sh "$INCLUDE_DIR/webgpu" 2>/dev/null | cut -f1)
    log_info "Header sizes: mgfx=$MGFX_SIZE, webgpu=$WEBGPU_SIZE"
done

# Verify all slices exist
log_info "Verifying build outputs..."
for config in "${PLATFORMS[@]}"; do
    parse_config "$config"
    LIB_PATH="$STAGING_DIR/$SLICE_NAME/lib/libmgfx.a"
    HEADER_PATH="$STAGING_DIR/$SLICE_NAME/include/mgfx/mgfx.h"

    if [ ! -f "$LIB_PATH" ]; then
        log_error "Missing library: $LIB_PATH"
        exit 1
    fi

    if [ ! -f "$HEADER_PATH" ]; then
        log_error "Missing header: $HEADER_PATH"
        exit 1
    fi

    # Show library architectures
    log_info "Library $SLICE_NAME architectures: $(lipo -archs "$LIB_PATH" 2>/dev/null || echo "unknown")"

    if uses_v8 "$PRESET"; then
        if ! nm -gU "$LIB_PATH" 2>/dev/null | grep -q "__ZN2v87Isolate"; then
            log_error "V8 is not in $LIB_PATH"
            exit 1
        fi
        log_info "Library $SLICE_NAME has V8"
    fi
done

# Create XCFramework
log_info "Creating XCFramework..."

# Build xcodebuild arguments dynamically based on what was built
XCFRAMEWORK_ARGS=()
for config in "${PLATFORMS[@]}"; do
    parse_config "$config"
    XCFRAMEWORK_ARGS+=(-library "$STAGING_DIR/$SLICE_NAME/lib/libmgfx.a")
    XCFRAMEWORK_ARGS+=(-headers "$STAGING_DIR/$SLICE_NAME/include")
done

xcodebuild -create-xcframework \
    "${XCFRAMEWORK_ARGS[@]}" \
    -output "$OUTPUT_DIR/MGFX.xcframework"

if [ $? -eq 0 ]; then
    log_info "XCFramework created successfully!"
    log_info "Output: $OUTPUT_DIR/MGFX.xcframework"

    # Show framework structure
    echo ""
    log_info "Framework structure:"
    find "$OUTPUT_DIR/MGFX.xcframework" -maxdepth 2 -type d | head -20
else
    log_error "Failed to create XCFramework"
    exit 1
fi

# Optional: Create zip for distribution
if [ "$CREATE_ZIP" = true ]; then
    log_info "Creating distribution zip..."
    cd "$OUTPUT_DIR"
    zip -r MGFX.xcframework.zip MGFX.xcframework

    # Calculate checksum for Swift Package Manager
    CHECKSUM=$(swift package compute-checksum MGFX.xcframework.zip 2>/dev/null || shasum -a 256 MGFX.xcframework.zip | cut -d' ' -f1)
    log_info "Distribution zip: $OUTPUT_DIR/MGFX.xcframework.zip"
    log_info "Checksum: $CHECKSUM"
fi

log_info "Done!"
