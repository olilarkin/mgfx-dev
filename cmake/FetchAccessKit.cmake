# FetchAccessKit.cmake
# Downloads and configures AccessKit C bindings for accessibility support

include(FetchContent)

# AccessKit version to fetch
set(ACCESSKIT_VERSION "0.19.0" CACHE STRING "AccessKit version to download")

# Determine platform-specific library name
if(WIN32)
    set(ACCESSKIT_LIB_NAME "accesskit.lib")
elseif(APPLE)
    set(ACCESSKIT_LIB_NAME "libaccesskit.a")
elseif(UNIX)
    set(ACCESSKIT_LIB_NAME "libaccesskit.a")
else()
    message(FATAL_ERROR "Unsupported platform for AccessKit")
endif()

# Determine platform subdirectory
if(WIN32)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64")
            set(ACCESSKIT_PLATFORM "aarch64-pc-windows-msvc")
        else()
            set(ACCESSKIT_PLATFORM "x86_64-pc-windows-msvc")
        endif()
    else()
        set(ACCESSKIT_PLATFORM "i686-pc-windows-msvc")
    endif()
elseif(APPLE)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "arm64")
        set(ACCESSKIT_PLATFORM "aarch64-apple-darwin")
    else()
        set(ACCESSKIT_PLATFORM "x86_64-apple-darwin")
    endif()
elseif(UNIX)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
        set(ACCESSKIT_PLATFORM "aarch64-unknown-linux-gnu")
    else()
        set(ACCESSKIT_PLATFORM "x86_64-unknown-linux-gnu")
    endif()
endif()

# New AccessKit-C releases use a single zip with all platforms
set(ACCESSKIT_URL "https://github.com/AccessKit/accesskit-c/releases/download/${ACCESSKIT_VERSION}/accesskit-c-${ACCESSKIT_VERSION}.zip")

message(STATUS "Fetching AccessKit ${ACCESSKIT_VERSION} for ${ACCESSKIT_PLATFORM}")

FetchContent_Declare(
    accesskit
    URL ${ACCESSKIT_URL}
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

FetchContent_MakeAvailable(accesskit)

# New structure has platform subdirectories with pre-built libraries
set(ACCESSKIT_INCLUDE_DIR "${accesskit_SOURCE_DIR}/include")
set(ACCESSKIT_LIBRARY "${accesskit_SOURCE_DIR}/${ACCESSKIT_PLATFORM}/lib/${ACCESSKIT_LIB_NAME}")

# Check if accesskit target already exists (from Corrosion/Rust build)
if(NOT TARGET accesskit)
    # Create imported library target for pre-built static library
    add_library(accesskit STATIC IMPORTED GLOBAL)
    set_target_properties(accesskit PROPERTIES
        IMPORTED_LOCATION "${ACCESSKIT_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${ACCESSKIT_INCLUDE_DIR}"
    )
else()
    # Use existing target but add include directories
    target_include_directories(accesskit INTERFACE "${ACCESSKIT_INCLUDE_DIR}")
endif()

# Platform-specific link dependencies
if(APPLE)
    # macOS requires AppKit and other frameworks
    target_link_libraries(accesskit INTERFACE
        "-framework AppKit"
        "-framework CoreFoundation"
        "-framework CoreGraphics"
    )
elseif(WIN32)
    # Windows requires oleacc and other libraries
    target_link_libraries(accesskit INTERFACE
        oleacc
        uiautomationcore
        ole32
        user32
    )
elseif(UNIX)
    # Linux requires D-Bus for AT-SPI
    find_package(PkgConfig QUIET)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(DBUS dbus-1)
        if(DBUS_FOUND)
            target_link_libraries(accesskit INTERFACE ${DBUS_LIBRARIES})
            target_include_directories(accesskit INTERFACE ${DBUS_INCLUDE_DIRS})
        endif()
    endif()
endif()

message(STATUS "AccessKit include: ${ACCESSKIT_INCLUDE_DIR}")
message(STATUS "AccessKit library: ${ACCESSKIT_LIBRARY}")
