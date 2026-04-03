# Build configuration
NINJA_ARGS = -G Ninja
CCACHE_ARGS = -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache

# Platform-specific FetchContent caches (Skia binaries differ per platform)
FETCHCONTENT_CACHE_MAC = -DFETCHCONTENT_BASE_DIR=$(CURDIR)/../mgfx-cache/mac
FETCHCONTENT_CACHE_WEB = -DFETCHCONTENT_BASE_DIR=$(CURDIR)/../mgfx-cache/web
FETCHCONTENT_CACHE_IOS = -DFETCHCONTENT_BASE_DIR=$(CURDIR)/../mgfx-cache/ios

# Static/shared option (use STATIC=1 for static builds)
ifdef STATIC
	LINK_ARGS = -DMGFX_STATIC=ON
	LINK_SUFFIX = -static
else
	LINK_ARGS = -DMGFX_STATIC=OFF
	LINK_SUFFIX =
endif

# Camera support (use CAMERA=1 to enable)
ifdef CAMERA
	CAMERA_ARGS = -DMGFX_ENABLE_CAMERA=ON
else
	CAMERA_ARGS =
endif

# ONNX Runtime support (use ONNX=1 to enable)
ifdef ONNX
	ONNX_ARGS = -DMGFX_ENABLE_ONNX=ON
else
	ONNX_ARGS =
endif

# Native builds
.PHONY: debug release

debug:
	cmake -B build/debug$(LINK_SUFFIX) $(NINJA_ARGS) $(CCACHE_ARGS) $(FETCHCONTENT_CACHE_MAC) $(LINK_ARGS) $(CAMERA_ARGS) $(ONNX_ARGS) -DCMAKE_BUILD_TYPE=Debug
	cmake --build build/debug$(LINK_SUFFIX)

release:
	cmake -B build/release$(LINK_SUFFIX) $(NINJA_ARGS) $(CCACHE_ARGS) $(FETCHCONTENT_CACHE_MAC) $(LINK_ARGS) $(CAMERA_ARGS) $(ONNX_ARGS) -DCMAKE_BUILD_TYPE=Release
	cmake --build build/release$(LINK_SUFFIX)

# Web builds (Emscripten)
.PHONY: web-debug web-release web-lib-release

web-debug:
	emcmake cmake -B build/web-debug $(NINJA_ARGS) $(FETCHCONTENT_CACHE_WEB) -DCMAKE_BUILD_TYPE=Debug
	cmake --build build/web-debug

web-release:
	emcmake cmake -B build/web-release $(NINJA_ARGS) $(FETCHCONTENT_CACHE_WEB) -DCMAKE_BUILD_TYPE=Release
	cmake --build build/web-release

web-lib-release:
	emcmake cmake -B build/web-lib-release $(NINJA_ARGS) $(FETCHCONTENT_CACHE_WEB) -DMGFX_BUILD_EXAMPLES=OFF -DCMAKE_BUILD_TYPE=Release
	cmake --build build/web-lib-release

# iOS builds
.PHONY: ios-release ios-simulator-release

ios-release:
	cmake -B build/ios-release $(NINJA_ARGS) $(FETCHCONTENT_CACHE_IOS) -DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/cmake/toolchains/ios.cmake -DCMAKE_BUILD_TYPE=Release
	cmake --build build/ios-release

ios-simulator-release:
	cmake -B build/ios-simulator-release $(NINJA_ARGS) $(FETCHCONTENT_CACHE_IOS) -DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/cmake/toolchains/ios-simulator.cmake -DCMAKE_BUILD_TYPE=Release
	cmake --build build/ios-simulator-release

# Clean targets
.PHONY: clean clean-web clean-ios clean-all

clean:
	rm -rf build/debug build/debug-static build/release build/release-static

clean-web:
	rm -rf build/web-debug build/web-release build/web-lib-release

clean-ios:
	rm -rf build/ios-release build/ios-simulator-release

clean-all:
	rm -rf build
