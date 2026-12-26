# Build configuration
NINJA_ARGS = -G Ninja
# Use ccache when it is installed; otherwise clear the launcher (an empty value
# also overrides a ccache launcher left in an existing build's CMake cache)
CCACHE := $(shell command -v ccache 2>/dev/null)
ifneq ($(CCACHE),)
	CCACHE_ARGS = -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
else
	CCACHE_ARGS = -DCMAKE_C_COMPILER_LAUNCHER= -DCMAKE_CXX_COMPILER_LAUNCHER=
endif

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

# WebGL for scripts, via ANGLE (use WEBGL=1 to enable)
ifdef WEBGL
	WEBGL_ARGS = -DMGFX_ENABLE_WEBGL=ON
else
	WEBGL_ARGS =
endif

# Movie playback (use VIDEO=1 to enable; AVFoundation on macOS and iOS, libmpv elsewhere)
ifdef VIDEO
	VIDEO_ARGS = -DMGFX_ENABLE_VIDEO=ON
else
	VIDEO_ARGS =
endif

# Native builds
MIDI_ARGS = -DMGFX_ENABLE_MIDI=$(if $(filter 1,$(MIDI)),ON,OFF)
ABLETON_LINK_ARGS = -DMGFX_ENABLE_LINK=$(if $(filter 1,$(ABLETON_LINK)),ON,OFF)
.PHONY: debug release cli

# WEB=1 embeds the browser runtime, for compile --web
CLI_WEB_RUNTIME = $(if $(filter 1,$(WEB)),$(CURDIR)/build/web-lib-release/web)
cli: $(if $(filter 1,$(WEB)),web-runtime) ## Build the mgfx CLI (build/cli; WEB=1 for compile --web)
	cmake -B build/cli $(NINJA_ARGS) $(CCACHE_ARGS) $(FETCHCONTENT_CACHE_NATIVE) -DCMAKE_BUILD_TYPE=Release -DMGFX_BUILD_CLI=ON -DMGFX_STATIC=ON -DMGFX_CLI_WEB_RUNTIME="$(CLI_WEB_RUNTIME)" -DMGFX_BUILD_EXAMPLES=OFF -DJSENGINE_BUILD_TESTS=OFF
	cmake --build build/cli --target mgfx_cli

debug: ## Configure and build debug
	cmake -B build/debug$(LINK_SUFFIX) $(NINJA_ARGS) $(CCACHE_ARGS) $(FETCHCONTENT_CACHE_NATIVE) $(LINK_ARGS) $(CAMERA_ARGS) $(MIDI_ARGS) $(ABLETON_LINK_ARGS) $(WEBGL_ARGS) $(VIDEO_ARGS) -DCMAKE_BUILD_TYPE=Debug
	cmake --build build/debug$(LINK_SUFFIX)

release: ## Configure and build release
	cmake -B build/release$(LINK_SUFFIX) $(NINJA_ARGS) $(CCACHE_ARGS) $(FETCHCONTENT_CACHE_NATIVE) $(LINK_ARGS) $(CAMERA_ARGS) $(MIDI_ARGS) $(ABLETON_LINK_ARGS) $(WEBGL_ARGS) $(VIDEO_ARGS) -DCMAKE_BUILD_TYPE=Release
	cmake --build build/release$(LINK_SUFFIX)

# Web builds (Emscripten): Skia Graphite on the browser's WebGPU
#
# The wasm Skia archives only link with the Emscripten release they were built
# with (FetchSkia.cmake checks it against the archive's metadata.json), so the
# web targets use an emsdk of their own in the FetchContent cache instead of
# whatever emcc is on PATH. Update WEB_EMSCRIPTEN_VERSION together with
# SKIA_VERSION when the archive's metadata.json names a different release.
WEB_EMSCRIPTEN_VERSION = 4.0.7
WEB_EMSDK = $(CURDIR)/../mgfx-cache/web/emsdk
WEB_EMSDK_STAMP = $(WEB_EMSDK)/.mgfx-emscripten-$(WEB_EMSCRIPTEN_VERSION)
# emsdk_env.sh has to be sourced from its own directory under plain sh
WEB_ENV = cd $(WEB_EMSDK) && . ./emsdk_env.sh >/dev/null 2>&1 && cd $(CURDIR)
WEB_PORT = 8000
# The camera works in a browser (SDL's getUserMedia backend), so the web builds have it
WEB_CMAKE_ARGS = -DMGFX_ENABLE_CAMERA=ON -DJSENGINE_BUILD_TESTS=OFF -DBUILD_TESTING=OFF

.PHONY: web-emsdk web-sketches web-debug web-release web-lib-release web-runtime web-serve web-serve-examples

$(WEB_EMSDK_STAMP):
	if [ -d $(WEB_EMSDK) ]; then git -C $(WEB_EMSDK) pull --ff-only; else git clone --depth 1 https://github.com/emscripten-core/emsdk.git $(WEB_EMSDK); fi
	cd $(WEB_EMSDK) && ./emsdk install $(WEB_EMSCRIPTEN_VERSION) && ./emsdk activate $(WEB_EMSCRIPTEN_VERSION)
	touch $@

web-emsdk: $(WEB_EMSDK_STAMP) ## Install the pinned Emscripten SDK in the cache

web-debug: web-emsdk ## Build the web examples (debug)
	$(WEB_ENV) && emcmake cmake -B build/web-debug $(NINJA_ARGS) $(CCACHE_ARGS) $(FETCHCONTENT_CACHE_WEB) $(WEB_CMAKE_ARGS) -DCMAKE_BUILD_TYPE=Debug
	$(WEB_ENV) && cmake --build build/web-debug

web-release: web-emsdk ## Build the web examples (release)
	$(WEB_ENV) && emcmake cmake -B build/web-release $(NINJA_ARGS) $(CCACHE_ARGS) $(FETCHCONTENT_CACHE_WEB) $(WEB_CMAKE_ARGS) -DCMAKE_BUILD_TYPE=Release
	$(WEB_ENV) && cmake --build build/web-release

# Bundles for the browser runtime's page. tools/wasm/stage_project.cmake adds
# them to the project if they are there, so run this before a web build.
# Left out: scripts that need WebGL, which the browser runtime does not have.
WEB_SKETCHES = build/web-sketches
WEB_ESBUILD = examples/typegpu/node_modules/.bin/esbuild --bundle --format=esm --log-level=warning
# The sketches of the public mgfx-examples repository. Set this to use a checkout of your own.
MGFX_EXAMPLES = build/mgfx-examples
web-sketches: ## Bundle the TypeScript, TypeGPU, Three.js, p5.js and mgfx-examples sketches for the web (needs npm)
	[ -d examples/typegpu/node_modules/typegpu ] || npm ci --prefix examples/typegpu --no-audit --no-fund
	[ -d examples/three_js/node_modules/three ] || npm ci --prefix examples/three_js --omit=dev --no-audit --no-fund
	npm run build --prefix examples/typegpu
	mkdir -p $(WEB_SKETCHES)/typegpu
	cp examples/typegpu/dist/rendering/*.js examples/typegpu/dist/simple/*.js examples/typegpu/dist/simulation/*.js examples/typegpu/upstream/LICENSE $(WEB_SKETCHES)/typegpu
	$(WEB_ESBUILD) --outdir=$(WEB_SKETCHES)/typescript $(addprefix examples/typescript/,bloom.ts escher.ts koi.ts moon-song.ts sketch.ts)
	$(WEB_ESBUILD) --outfile=$(WEB_SKETCHES)/typescript/mycelium.js examples/typescript/mycelium/main.ts
	$(WEB_ESBUILD) --minify --outfile=$(WEB_SKETCHES)/three/torus_knot.js examples/three_js/main.js
	python3 examples/p5_js/bundle_web.py $(WEB_SKETCHES)/p5
ifeq ($(MGFX_EXAMPLES),build/mgfx-examples)
	if [ -d $(MGFX_EXAMPLES) ]; then git -C $(MGFX_EXAMPLES) pull --ff-only; else git clone --depth 1 https://github.com/olilarkin/mgfx-examples.git $(MGFX_EXAMPLES); fi
endif
	mkdir -p $(WEB_SKETCHES)/examples
	cp -R $(MGFX_EXAMPLES)/images $(MGFX_EXAMPLES)/LICENSE $(WEB_SKETCHES)/examples
	@# Some of them are in this repository too, and on the page already
	for f in $(MGFX_EXAMPLES)/*.js; do \
	  n=$$(basename $$f); \
	  [ -e examples/js_canvas/scripts/$$n ] || [ -e examples/webgpu_js_demo/$$n ] || cp $$f $(WEB_SKETCHES)/examples; \
	done

web-lib-release: web-emsdk ## Build all web targets except the examples
	$(WEB_ENV) && emcmake cmake -B build/web-lib-release $(NINJA_ARGS) $(CCACHE_ARGS) $(FETCHCONTENT_CACHE_WEB) $(WEB_CMAKE_ARGS) -DMGFX_BUILD_EXAMPLES=OFF -DCMAKE_BUILD_TYPE=Release
	$(WEB_ENV) && cmake --build build/web-lib-release

# The browser runtime only (mgfx.js + mgfx.wasm, host page, demo project)
web-runtime: web-emsdk ## Build only the browser runtime, host page and demo project
	$(WEB_ENV) && emcmake cmake -B build/web-lib-release $(NINJA_ARGS) $(CCACHE_ARGS) $(FETCHCONTENT_CACHE_WEB) $(WEB_CMAKE_ARGS) -DMGFX_BUILD_EXAMPLES=OFF -DCMAKE_BUILD_TYPE=Release
	$(WEB_ENV) && cmake --build build/web-lib-release --target mgfx_web

# WebGPU needs a secure context: localhost is one
web-serve: web-runtime ## Build the browser runtime and serve it on localhost
	python3 tools/wasm/serve.py build/web-lib-release/web $(WEB_PORT)

# The C++ examples (and the runtime, under web/), with an index page
web-serve-examples: web-release ## Build the web examples and serve them on localhost
	python3 tools/wasm/serve.py build/web-release $(WEB_PORT)

SCREENSAVER_OPTIONS = -DCMAKE_BUILD_TYPE=Release -DMGFX_STATIC=ON -DMGFX_BUILD_SCREENSAVER=ON \
  -DMGFX_ENABLE_IMGUI=OFF \
  -DMGFX_BUILD_EXAMPLES=OFF -DJSENGINE_BUILD_TESTS=OFF $(if $(filter mac,$(HOST_PLATFORM)),-DMGFX_ENABLE_JS_JSC=ON) \
  $(CAMERA_ARGS) $(MIDI_ARGS) $(ABLETON_LINK_ARGS) $(WEBGL_ARGS) $(VIDEO_ARGS) $(SCREENSAVER_ARGS)
.PHONY: screensaver
screensaver: ## Build the macOS or Windows JavaScript screen saver
	cmake -B build/screensaver $(NINJA_ARGS) $(CCACHE_ARGS) $(FETCHCONTENT_CACHE_NATIVE) $(SCREENSAVER_OPTIONS)
	cmake --build build/screensaver --target screensaver

# iOS builds
.PHONY: ios-release ios-simulator-release

ios-release: ## Build for iOS devices
	cmake -B build/ios-release $(NINJA_ARGS) $(FETCHCONTENT_CACHE_IOS) -DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/cmake/toolchains/ios.cmake -DCMAKE_BUILD_TYPE=Release $(VIDEO_ARGS)
	cmake --build build/ios-release

ios-simulator-release: ## Build for the iOS simulator
	cmake -B build/ios-simulator-release $(NINJA_ARGS) $(FETCHCONTENT_CACHE_IOS) -DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/cmake/toolchains/ios-simulator.cmake -DCMAKE_BUILD_TYPE=Release $(VIDEO_ARGS)
	cmake --build build/ios-simulator-release

# MGFX.xcframework for macOS, iOS and visionOS, in build/
# Pass script options with XCFRAMEWORK_ARGS, e.g. make xcframework XCFRAMEWORK_ARGS="--macos-only --arm64"
.PHONY: xcframework
xcframework: ## Build MGFX.xcframework and check that each slice links
	./scripts/build-xcframework.sh $(XCFRAMEWORK_ARGS)
	./scripts/check-xcframework.sh $(if $(filter --macos-only --ios-only --visionos-only --no-visionos,$(XCFRAMEWORK_ARGS)),--partial)

# Clean targets
.PHONY: clean clean-web clean-ios clean-all

clean: ## Remove native debug and release builds
	rm -rf build/debug build/debug-static build/release build/release-static

clean-web: ## Remove web builds
	rm -rf build/web-debug build/web-release build/web-lib-release

clean-ios: ## Remove iOS builds
	rm -rf build/ios-release build/ios-simulator-release

clean-all: ## Remove the whole build directory
	rm -rf build

# List the targets: the text after "##" on a target's line is its description
.PHONY: help
help: ## Show this help
	@awk -F ':.*## ' '/^[a-zA-Z0-9_-]+:.*## / { printf "  %-24s %s\n", $$1, $$2 }' $(firstword $(MAKEFILE_LIST))
	@echo
	@echo "Options for debug and release: STATIC=1 CAMERA=1 WEBGL=1 VIDEO=1 MIDI=1 ABLETON_LINK=1"
	@echo "Options for iOS: VIDEO=1"
	@echo "Options for xcframework: XCFRAMEWORK_ARGS=\"--macos-only --arm64 --zip ...\" (see scripts/build-xcframework.sh)"
