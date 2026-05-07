# FetchFilament.cmake — Locate prebuilt Filament from out-of-tree install dir
#
# This module does NOT download or build Filament. Filament must already be built via
# scripts/build_filament.sh, which installs to ../mgfx-cache/filament-install/<platform>/.
# The reason for the split: Filament's CMake is heavy and not friendly to add_subdirectory
# (host tools, samples, generated headers all interleave with library targets). Building
# once into a stable install dir and consuming via imported targets keeps MGFX's main build
# fast and avoids CMake option-name collisions.
#
# Creates the following imported targets:
#   filament::filament      Core renderer
#   filament::backend       Backend driver (with WebGPU)
#   filament::gltfio        glTF loader
#   filament::utils         Filament utilities
#   filament::filabridge    Material binary format
#   filament::filaflat      Material runtime
#   filament::geometry      Geometry helpers
#   filament::ibl           Image-based lighting
#   filament::math          Math library
#   filament::image         Image loading
#   filament::ktxreader     KTX texture format reader
#   filament::all           INTERFACE target bundling all of the above + system deps

include(FetchContent)

# Cache layout matches scripts/build_filament.sh:
#   ../mgfx-cache/filament-install/<platform>/
get_filename_component(_MGFX_PARENT "${CMAKE_SOURCE_DIR}" DIRECTORY)
set(MGFX_FILAMENT_INSTALL_ROOT "${_MGFX_PARENT}/mgfx-cache/filament-install" CACHE PATH
    "Path to filament-install directory (output of scripts/build_filament.sh)")

if(APPLE)
    set(_FILAMENT_PLATFORM "mac")
elseif(WIN32)
    set(_FILAMENT_PLATFORM "win")
elseif(UNIX)
    set(_FILAMENT_PLATFORM "linux")
else()
    message(FATAL_ERROR "FetchFilament: unsupported platform")
endif()

set(FILAMENT_INSTALL_DIR "${MGFX_FILAMENT_INSTALL_ROOT}/${_FILAMENT_PLATFORM}")

if(NOT EXISTS "${FILAMENT_INSTALL_DIR}")
    message(FATAL_ERROR
        "Filament install dir not found: ${FILAMENT_INSTALL_DIR}\n"
        "Run 'scripts/build_filament.sh' first to build Filament out-of-tree.\n"
        "Or pass -DMGFX_FILAMENT_INSTALL_ROOT=/path/to/install/root if it lives elsewhere.")
endif()

set(FILAMENT_INCLUDE_DIR "${FILAMENT_INSTALL_DIR}/include")

# Filament installs static archives. The lib subdir layout depends on platform/arch —
# normalize to the directory containing libfilament.a (or filament.lib).
if(WIN32)
    set(_FILAMENT_LIB_EXT ".lib")
    set(_FILAMENT_LIB_PREFIX "")
else()
    set(_FILAMENT_LIB_EXT ".a")
    set(_FILAMENT_LIB_PREFIX "lib")
endif()

# Find libfilament.a — Filament installs by arch subdirs (e.g. lib/arm64/, lib/x86_64/, lib/universal/)
file(GLOB_RECURSE _FILAMENT_CORE_LIB
    "${FILAMENT_INSTALL_DIR}/lib/*${_FILAMENT_LIB_PREFIX}filament${_FILAMENT_LIB_EXT}")
list(LENGTH _FILAMENT_CORE_LIB _N)
if(_N EQUAL 0)
    message(FATAL_ERROR
        "Could not locate libfilament under ${FILAMENT_INSTALL_DIR}/lib. "
        "Install layout may have changed; please inspect.")
endif()
list(GET _FILAMENT_CORE_LIB 0 _FILAMENT_CORE_LIB_PATH)
get_filename_component(FILAMENT_LIB_DIR "${_FILAMENT_CORE_LIB_PATH}" DIRECTORY)
message(STATUS "Filament libs: ${FILAMENT_LIB_DIR}")

# Helper to declare an imported static library
function(_mgfx_filament_lib name)
    set(_path "${FILAMENT_LIB_DIR}/${_FILAMENT_LIB_PREFIX}${name}${_FILAMENT_LIB_EXT}")
    if(NOT EXISTS "${_path}")
        message(WARNING "Filament: expected library missing: ${_path}")
        return()
    endif()
    add_library(filament::${name} STATIC IMPORTED GLOBAL)
    set_target_properties(filament::${name} PROPERTIES
        IMPORTED_LOCATION "${_path}"
        INTERFACE_INCLUDE_DIRECTORIES "${FILAMENT_INCLUDE_DIR}")
endfunction()

# Filament's library list. Order matters for static link resolution on Linux (we
# wrap the whole set in --start-group/--end-group below to handle cycles).
set(_FILAMENT_LIBS
    filament         # core renderer
    backend          # backend driver (with WebGPU)
    gltfio           # full gltfio (uses ResourceLoader, basis transcoder, stb, etc.)
    gltfio_core      # minimal gltfio variant (still installed, harmless to link)
    uberarchive      # provides UBERARCHIVE_DEFAULT_DATA/SIZE for createUbershaderProvider
    uberzlib         # uberz archive parser (used by ArchiveCache inside gltfio)
    filabridge
    filaflat
    shaders          # bundled material shader binaries
    geometry
    ibl
    ibl-lite
    image
    imageio-lite
    ktxreader
    filamat          # runtime material compiler (filament::Material::Builder().package(...))
    matp             # material parser (transitive of filamat)
    filameshio       # .filamesh loader (used by Filament samples like suzanne.cpp)
    camutils         # CameraManipulator (orbit/free-cam helper used by Filament samples)
    utils
    abseil           # transitive (used by Tint inside backend)
    webgpu_dawn      # Filament's bundled Dawn — links the WebGPU backend
    basis_transcoder
    dracodec         # glTF Draco compression decoder
    meshoptimizer    # transitive geometry optimization
    smol-v
    stb              # transitive (gltfio image decoding)
    zstd             # transitive (uberarchive decompression)
    mikktspace       # tangent space generation
)

foreach(_lib IN LISTS _FILAMENT_LIBS)
    _mgfx_filament_lib(${_lib})
endforeach()

# Aggregate INTERFACE target bundling all Filament libraries + platform deps.
add_library(filament_all INTERFACE)
add_library(filament::all ALIAS filament_all)

target_include_directories(filament_all SYSTEM INTERFACE "${FILAMENT_INCLUDE_DIR}")

if(UNIX AND NOT APPLE)
    # Linux: wrap in --start-group/--end-group for cyclic static deps.
    target_link_libraries(filament_all INTERFACE -Wl,--start-group)
endif()
foreach(_lib IN LISTS _FILAMENT_LIBS)
    if(TARGET filament::${_lib})
        target_link_libraries(filament_all INTERFACE filament::${_lib})
    endif()
endforeach()
if(UNIX AND NOT APPLE)
    target_link_libraries(filament_all INTERFACE -Wl,--end-group)
endif()

# Platform-specific system frameworks/libs Filament needs.
if(APPLE)
    find_library(METAL_FRAMEWORK Metal REQUIRED)
    find_library(QUARTZCORE_FRAMEWORK QuartzCore REQUIRED)
    find_library(COREVIDEO_FRAMEWORK CoreVideo REQUIRED)
    find_library(IOKIT_FRAMEWORK IOKit REQUIRED)
    find_library(IOSURFACE_FRAMEWORK IOSurface REQUIRED)
    find_library(COCOA_FRAMEWORK Cocoa)
    target_link_libraries(filament_all INTERFACE
        ${METAL_FRAMEWORK}
        ${QUARTZCORE_FRAMEWORK}
        ${COREVIDEO_FRAMEWORK}
        ${IOKIT_FRAMEWORK}
        ${IOSURFACE_FRAMEWORK})
    if(COCOA_FRAMEWORK)
        target_link_libraries(filament_all INTERFACE ${COCOA_FRAMEWORK})
    endif()
elseif(WIN32)
    target_link_libraries(filament_all INTERFACE d3d12 dxgi dxguid)
elseif(UNIX)
    target_link_libraries(filament_all INTERFACE dl pthread)
endif()

message(STATUS "Filament: install dir = ${FILAMENT_INSTALL_DIR}")
message(STATUS "Filament: include dir = ${FILAMENT_INCLUDE_DIR}")
