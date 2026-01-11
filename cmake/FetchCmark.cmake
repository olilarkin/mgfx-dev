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

FetchContent_MakeAvailable(cmark)

# Create alias for consistent naming
# cmark 0.31+ uses standard BUILD_SHARED_LIBS and creates a single 'cmark' target
if(TARGET cmark AND NOT TARGET cmark::cmark)
    add_library(cmark::cmark ALIAS cmark)
endif()

message(STATUS "cmark: Version ${CMARK_VERSION} fetched successfully")
