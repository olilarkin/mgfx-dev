# FetchCmark.cmake - Download and configure cmark (CommonMark parser)
#
# cmark is the C reference implementation of CommonMark:
# https://github.com/commonmark/cmark
#
# Creates the following imported target:
#   cmark::cmark - cmark library

include(FetchContent)

set(CMARK_VERSION "0.31.1" CACHE STRING "cmark version to download")

# Keep cmark's library, testing and iOS bundle options local to its build.
function(mgfx_add_cmark)
    set(BUILD_TESTING OFF)
    set(BUILD_SHARED_LIBS OFF)
    set(CMAKE_MACOSX_BUNDLE OFF)
    # cmark 0.31.1 declares CMake 3.7. Honor normal option variables (CMP0077)
    # and avoid the deprecated pre-3.10 compatibility mode on CMake 4.
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    if(NOT CMAKE_POLICY_VERSION_MINIMUM OR CMAKE_POLICY_VERSION_MINIMUM VERSION_LESS 3.13)
        set(CMAKE_POLICY_VERSION_MINIMUM 3.13)
    endif()

    # Exclude cmark's executables and install rules from MGFX packages.
    set(exclude)
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.28)
        set(exclude EXCLUDE_FROM_ALL)
    endif()
    FetchContent_Declare(
        cmark
        GIT_REPOSITORY https://github.com/commonmark/cmark.git
        GIT_TAG ${CMARK_VERSION}
        GIT_SHALLOW TRUE
        ${exclude}
    )
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.28)
        FetchContent_MakeAvailable(cmark)
    else()
        # Older FetchContent versions require manual exclusion.
        FetchContent_GetProperties(cmark)
        if(NOT cmark_POPULATED)
            FetchContent_Populate(cmark)
            add_subdirectory("${cmark_SOURCE_DIR}" "${cmark_BINARY_DIR}" EXCLUDE_FROM_ALL)
        endif()
    endif()
endfunction()

mgfx_add_cmark()

if(TARGET cmark AND NOT TARGET cmark::cmark)
    add_library(cmark::cmark ALIAS cmark)
endif()

message(STATUS "cmark: Version ${CMARK_VERSION} fetched successfully")
