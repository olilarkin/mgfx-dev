# Build configuration
NINJA_ARGS = -G Ninja
CCACHE_ARGS = -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache

# Static/shared option (use STATIC=1 for static builds)
ifdef STATIC
	LINK_ARGS = -DMGFX_STATIC=ON
	LINK_SUFFIX = -static
else
	LINK_ARGS = -DMGFX_STATIC=OFF
	LINK_SUFFIX =
endif

# Native builds
.PHONY: debug release

debug:
	cmake -B build/debug$(LINK_SUFFIX) $(NINJA_ARGS) $(CCACHE_ARGS) $(LINK_ARGS) -DCMAKE_BUILD_TYPE=Debug
	cmake --build build/debug$(LINK_SUFFIX)

release:
	cmake -B build/release$(LINK_SUFFIX) $(NINJA_ARGS) $(CCACHE_ARGS) $(LINK_ARGS) -DCMAKE_BUILD_TYPE=Release
	cmake --build build/release$(LINK_SUFFIX)

# Web builds (Emscripten)
.PHONY: web-debug web-release

web-debug:
	emcmake cmake -B build/web-debug $(NINJA_ARGS) -DCMAKE_BUILD_TYPE=Debug
	cmake --build build/web-debug

web-release:
	emcmake cmake -B build/web-release $(NINJA_ARGS) -DCMAKE_BUILD_TYPE=Release
	cmake --build build/web-release

# Clean targets
.PHONY: clean clean-web clean-all

clean:
	rm -rf build/debug build/debug-static build/release build/release-static

clean-web:
	rm -rf build/web-debug build/web-release

clean-all:
	rm -rf build
