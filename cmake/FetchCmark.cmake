# FetchCmark.cmake - Download and configure cmark (CommonMark parser)
#
# cmark is the C reference implementation of CommonMark:
# https://github.com/commonmark/cmark
#
# Creates the following imported target:
#   cmark::cmark - cmark library

include(FetchContent)

set(CMARK_VERSION "0.31.1" CACHE STRING "cmark version to download")

# cmark build options - we only need the static library
set(CMARK_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    cmark
    GIT_REPOSITORY https://github.com/commonmark/cmark.git
    GIT_TAG ${CMARK_VERSION}
    GIT_SHALLOW TRUE
)

# Use manual population with EXCLUDE_FROM_ALL to prevent cmark's install() rules
# from being included when running cmake --install (e.g., for xcframework builds)
FetchContent_GetProperties(cmark)
if(NOT cmark_POPULATED)
    FetchContent_Populate(cmark)
    # For iOS builds, cmark's install() for cmark_exe causes errors because it lacks
    # BUNDLE DESTINATION for MACOSX_BUNDLE executables. Disable MACOSX_BUNDLE globally
    # during cmark configuration to work around this.
    set(CMAKE_MACOSX_BUNDLE_SAVE ${CMAKE_MACOSX_BUNDLE})
    set(CMAKE_MACOSX_BUNDLE OFF)
    add_subdirectory(${cmark_SOURCE_DIR} ${cmark_BINARY_DIR} EXCLUDE_FROM_ALL)
    set(CMAKE_MACOSX_BUNDLE ${CMAKE_MACOSX_BUNDLE_SAVE})
endif()

# Create alias for consistent naming
# cmark 0.31+ uses standard BUILD_SHARED_LIBS and creates a single 'cmark' target
if(TARGET cmark AND NOT TARGET cmark::cmark)
    add_library(cmark::cmark ALIAS cmark)
endif()

message(STATUS "cmark: Version ${CMARK_VERSION} fetched successfully")
