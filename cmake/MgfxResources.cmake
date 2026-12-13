# MgfxResources.cmake
# CMake helpers for MGFX resource management
#
# Functions:
#   mgfx_embed_resources(TARGET <target> RESOURCES <file1> [file2...] [BASE_DIR <dir>])
#   mgfx_preload_resources(TARGET <target> RESOURCES <file1> [file2...] [MOUNT_POINT <path>])

# Embed resources into the binary as static data
# Resources are registered with ResourceManager at static init time
#
# Usage:
#   mgfx_embed_resources(TARGET my_app
#       BASE_DIR res
#       RESOURCES
#           images/logo.png
#           images/icon.png
#   )
#
# This embeds the files and registers them as:
#   res://images/logo.png
#   res://images/icon.png
#
# This file's folder, for the helper script; projects that use MGFX from
# outside its source tree call these functions with their own source dir.
set(_MGFX_RESOURCES_CMAKE_DIR "${CMAKE_CURRENT_LIST_DIR}" CACHE INTERNAL "")

function(mgfx_embed_resources)
    cmake_parse_arguments(PARSE_ARGV 0 ARG "" "TARGET;BASE_DIR" "RESOURCES")

    if(NOT ARG_TARGET)
        message(FATAL_ERROR "mgfx_embed_resources: TARGET is required")
    endif()

    if(NOT ARG_RESOURCES)
        message(FATAL_ERROR "mgfx_embed_resources: RESOURCES is required")
    endif()

    # Default base directory is current source dir
    if(NOT ARG_BASE_DIR)
        set(ARG_BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()

    # Resolve base directory
    if(NOT IS_ABSOLUTE "${ARG_BASE_DIR}")
        set(ARG_BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/${ARG_BASE_DIR}")
    endif()

    set(GENERATED_SOURCES "")

    # Create a subdirectory for this target's embedded resources
    set(EMBED_DIR "${CMAKE_CURRENT_BINARY_DIR}/${ARG_TARGET}_resources")
    file(MAKE_DIRECTORY "${EMBED_DIR}")

    foreach(RESOURCE ${ARG_RESOURCES})
        # Build input path
        set(INPUT_FILE "${ARG_BASE_DIR}/${RESOURCE}")

        # Generate virtual path (res://path/to/file)
        set(VIRTUAL_PATH "res://${RESOURCE}")

        # Generate output path for the C++ file in the target's subdirectory
        string(MAKE_C_IDENTIFIER "${RESOURCE}" RESOURCE_ID)
        set(OUTPUT_FILE "${EMBED_DIR}/embedded_${RESOURCE_ID}.cpp")

        # Add custom command to generate the embedded source
        add_custom_command(
            OUTPUT "${OUTPUT_FILE}"
            COMMAND ${CMAKE_COMMAND}
                -DINPUT_FILE=${INPUT_FILE}
                -DOUTPUT_FILE=${OUTPUT_FILE}
                -DVIRTUAL_PATH=${VIRTUAL_PATH}
                -P ${_MGFX_RESOURCES_CMAKE_DIR}/embed_resource.cmake
            DEPENDS "${INPUT_FILE}" "${_MGFX_RESOURCES_CMAKE_DIR}/embed_resource.cmake"
            COMMENT "Embedding resource: ${RESOURCE}"
        )

        list(APPEND GENERATED_SOURCES "${OUTPUT_FILE}")
    endforeach()

    # Add generated sources to target
    target_sources(${ARG_TARGET} PRIVATE ${GENERATED_SOURCES})

    # Define MGFX_EMBEDDED_RESOURCES so code can detect embedded mode
    target_compile_definitions(${ARG_TARGET} PRIVATE MGFX_EMBEDDED_RESOURCES)
endfunction()


# Preload resources for Emscripten builds
# Uses --preload-file to package resources into the .data file
#
# Usage:
#   mgfx_preload_resources(TARGET my_app
#       MOUNT_POINT /res
#       RESOURCES
#           res/images/logo.png
#           res/images/icon.png
#   )
#
function(mgfx_preload_resources)
    cmake_parse_arguments(PARSE_ARGV 0 ARG "" "TARGET;MOUNT_POINT" "RESOURCES")

    if(NOT ARG_TARGET)
        message(FATAL_ERROR "mgfx_preload_resources: TARGET is required")
    endif()

    if(NOT ARG_RESOURCES)
        message(FATAL_ERROR "mgfx_preload_resources: RESOURCES is required")
    endif()

    if(NOT EMSCRIPTEN)
        message(WARNING "mgfx_preload_resources: Only applicable for Emscripten builds")
        return()
    endif()

    # Default mount point
    if(NOT ARG_MOUNT_POINT)
        set(ARG_MOUNT_POINT "/")
    endif()

    # Build preload arguments
    set(PRELOAD_ARGS "")
    foreach(RESOURCE ${ARG_RESOURCES})
        # Resolve to absolute path
        if(NOT IS_ABSOLUTE "${RESOURCE}")
            set(RESOURCE "${CMAKE_CURRENT_SOURCE_DIR}/${RESOURCE}")
        endif()

        # Get relative path for mount point
        file(RELATIVE_PATH REL_PATH "${CMAKE_CURRENT_SOURCE_DIR}" "${RESOURCE}")

        list(APPEND PRELOAD_ARGS "--preload-file" "${RESOURCE}@${ARG_MOUNT_POINT}/${REL_PATH}")
    endforeach()

    target_link_options(${ARG_TARGET} PRIVATE ${PRELOAD_ARGS})
endfunction()
