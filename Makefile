# Build configuration
NINJA_ARGS = -G Ninja
CCACHE_ARGS = -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache

# Host platform name for the native FetchContent cache
ifeq ($(OS),Windows_NT)
	HOST_PLATFORM = win
else
	UNAME_S := $(shell uname -s)
	ifeq ($(UNAME_S),Darwin)
		HOST_PLATFORM = mac
	else ifeq ($(UNAME_S),Linux)
		HOST_PLATFORM = linux
	else
		HOST_PLATFORM = $(UNAME_S)
	endif
endif

# Platform-specific FetchContent caches (Skia binaries differ per platform)
FETCHCONTENT_CACHE_NATIVE = -DFETCHCONTENT_BASE_DIR=$(CURDIR)/../mgfx-cache/$(HOST_PLATFORM)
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

# Native builds
.PHONY: debug release

debug:
	cmake -B build/debug$(LINK_SUFFIX) $(NINJA_ARGS) $(CCACHE_ARGS) $(FETCHCONTENT_CACHE_NATIVE) $(LINK_ARGS) $(CAMERA_ARGS) -DCMAKE_BUILD_TYPE=Debug
	cmake --build build/debug$(LINK_SUFFIX)

release:
	cmake -B build/release$(LINK_SUFFIX) $(NINJA_ARGS) $(CCACHE_ARGS) $(FETCHCONTENT_CACHE_NATIVE) $(LINK_ARGS) $(CAMERA_ARGS) -DCMAKE_BUILD_TYPE=Release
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
