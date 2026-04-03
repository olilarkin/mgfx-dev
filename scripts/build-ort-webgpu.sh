#!/bin/bash
# Build ONNX Runtime with WebGPU EP using the same Dawn revision as Skia
#
# This script builds ONNX Runtime from source with the WebGPU execution provider,
# configured to use the exact Dawn revision that Skia m144 was built with.
# This ensures ABI compatibility so the Dawn proc table can be shared between
# MGFX (via Skia) and ORT's WebGPU EP at runtime.
#
# Usage:
#   ./scripts/build-ort-webgpu.sh [output-dir]
#
# Arguments:
#   output-dir - Where to build ORT (default: ../mgfx-cache/ort-webgpu)
#
# Then build MGFX with:
#   cmake -B build/release -G Ninja \
#     -DMGFX_ENABLE_ONNX=ON \
#     -DONNXRUNTIME_ROOT=../mgfx-cache/ort-webgpu/install \
#     -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/release

set -e

ORT_VERSION="${ORT_VERSION:-v1.24.4}"
# Dawn revision pinned to Skia m144 (from Skia DEPS file)
DAWN_REVISION="${DAWN_REVISION:-6acf6ef3fe237cd4be7b825389602c93a1f16f2f}"
# Default to mgfx-cache so it's shared across worktrees (like Skia)
BUILD_DIR="${1:-$(pwd)/../mgfx-cache/ort-webgpu}"
DAWN_SRC_DIR="${BUILD_DIR}/dawn-src"

echo "=== ONNX Runtime WebGPU Build ==="
echo "ORT version:   ${ORT_VERSION}"
echo "Dawn revision: ${DAWN_REVISION} (Skia m144)"
echo "Build dir:     ${BUILD_DIR}"

# Clone Dawn at Skia's exact revision
if [ ! -d "${DAWN_SRC_DIR}/.git" ]; then
    echo ""
    echo "=== Cloning Dawn at Skia m144 revision ==="
    git clone https://dawn.googlesource.com/dawn.git "${DAWN_SRC_DIR}" --no-checkout
    cd "${DAWN_SRC_DIR}" && git checkout "${DAWN_REVISION}"
    cd -
else
    echo "Using existing Dawn source at ${DAWN_SRC_DIR}"
    CURRENT_REV=$(cd "${DAWN_SRC_DIR}" && git rev-parse HEAD)
    if [ "${CURRENT_REV}" != "${DAWN_REVISION}" ]; then
        echo "Warning: Dawn source is at ${CURRENT_REV}, expected ${DAWN_REVISION}"
        echo "Run: cd ${DAWN_SRC_DIR} && git checkout ${DAWN_REVISION}"
    fi
fi

# Clone ONNX Runtime
if [ ! -d "${BUILD_DIR}/src" ]; then
    echo ""
    echo "=== Cloning ONNX Runtime ${ORT_VERSION} ==="
    git clone --depth 1 --branch "${ORT_VERSION}" \
        https://github.com/microsoft/onnxruntime.git "${BUILD_DIR}/src"
else
    echo "Using existing ORT source at ${BUILD_DIR}/src"
fi

# Build ONNX Runtime with custom Dawn source (matching Skia's revision)
echo ""
echo "=== Building ONNX Runtime with WebGPU EP ==="
echo "Using Dawn source at: ${DAWN_SRC_DIR}"
echo "This may take 20-40 minutes on first build..."
echo ""

cd "${BUILD_DIR}/src"
python3 tools/ci_build/build.py \
    --build_dir "${BUILD_DIR}/build" \
    --config Release \
    --parallel \
    --use_webgpu \
    --build_shared_lib \
    --skip_tests \
    --cmake_extra_defines \
        "onnxruntime_CUSTOM_DAWN_SRC_PATH=${DAWN_SRC_DIR}"

# Create install-like directory structure for ONNXRUNTIME_ROOT
echo ""
echo "=== Packaging ==="
INSTALL_DIR="${BUILD_DIR}/install"
mkdir -p "${INSTALL_DIR}/lib" "${INSTALL_DIR}/include"

# Copy libraries
if [ "$(uname)" = "Darwin" ]; then
    cp -a "${BUILD_DIR}/build/Release/"libonnxruntime*.dylib "${INSTALL_DIR}/lib/" 2>/dev/null || true
elif [ "$(uname)" = "Linux" ]; then
    cp -a "${BUILD_DIR}/build/Release/"libonnxruntime*.so* "${INSTALL_DIR}/lib/" 2>/dev/null || true
fi

# Copy headers
cp -a "${BUILD_DIR}/src/include/"* "${INSTALL_DIR}/include/"

echo ""
echo "=== Done! ==="
echo ""
echo "ONNX Runtime built successfully with WebGPU EP (Dawn @ Skia m144)."
echo ""
echo "Build MGFX with:"
echo "  cmake -B build/release -G Ninja \\"
echo "    -DMGFX_ENABLE_ONNX=ON \\"
echo "    -DONNXRUNTIME_ROOT=${INSTALL_DIR} \\"
echo "    -DCMAKE_BUILD_TYPE=Release"
echo "  cmake --build build/release"
echo ""
echo "Run:"
echo "  ./build/release/mnist_demo --provider webgpu"
