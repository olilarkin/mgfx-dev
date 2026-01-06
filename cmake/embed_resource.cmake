# embed_resource.cmake
# Converts a binary file to a C++ source file with embedded data
#
# Usage: cmake -DINPUT_FILE=path -DOUTPUT_FILE=path -DVIRTUAL_PATH=res://... -P embed_resource.cmake

if(NOT DEFINED INPUT_FILE)
    message(FATAL_ERROR "INPUT_FILE not defined")
endif()

if(NOT DEFINED OUTPUT_FILE)
    message(FATAL_ERROR "OUTPUT_FILE not defined")
endif()

if(NOT DEFINED VIRTUAL_PATH)
    message(FATAL_ERROR "VIRTUAL_PATH not defined")
endif()

# Get file size
file(SIZE "${INPUT_FILE}" FILE_SIZE)

# Generate valid C identifier from virtual path
string(MAKE_C_IDENTIFIER "${VIRTUAL_PATH}" RESOURCE_ID)

# Use xxd to generate hex array (much faster than CMake foreach)
# Fallback chain: xxd -> python -> cmake (slow)
find_program(XXD_EXECUTABLE xxd)
find_program(PYTHON_EXECUTABLE NAMES python3 python)

if(XXD_EXECUTABLE)
    # Use xxd -i to generate C-style hex array (Unix, Git Bash on Windows)
    execute_process(
        COMMAND ${XXD_EXECUTABLE} -i "${INPUT_FILE}"
        OUTPUT_VARIABLE XXD_OUTPUT
        RESULT_VARIABLE XXD_RESULT
    )
    if(NOT XXD_RESULT EQUAL 0)
        message(FATAL_ERROR "xxd failed for ${INPUT_FILE}")
    endif()
    # Extract just the hex array content (between { and })
    string(REGEX MATCH "\\{([^}]+)\\}" _ "${XXD_OUTPUT}")
    set(HEX_ARRAY "${CMAKE_MATCH_1}")
elseif(PYTHON_EXECUTABLE)
    # Use Python as fallback (works on Windows without xxd)
    set(PYTHON_SCRIPT "
import sys
with open(sys.argv[1], 'rb') as f:
    data = f.read()
for i, b in enumerate(data):
    if i % 16 == 0:
        print('\\n    ' if i > 0 else '\\n    ', end='')
    print(f'0x{b:02x}', end=', ' if i < len(data)-1 else '')
print()
")
    execute_process(
        COMMAND ${PYTHON_EXECUTABLE} -c "${PYTHON_SCRIPT}" "${INPUT_FILE}"
        OUTPUT_VARIABLE HEX_ARRAY
        RESULT_VARIABLE PYTHON_RESULT
    )
    if(NOT PYTHON_RESULT EQUAL 0)
        message(FATAL_ERROR "Python hex conversion failed for ${INPUT_FILE}")
    endif()
else()
    # Final fallback: Pure CMake (slow but always works)
    message(WARNING "Neither xxd nor python found - using slow CMake fallback for ${INPUT_FILE}")
    file(READ "${INPUT_FILE}" FILE_CONTENTS HEX)
    string(LENGTH "${FILE_CONTENTS}" HEX_LENGTH)
    set(HEX_ARRAY "\n")
    set(LINE_BYTES 0)
    math(EXPR LAST_INDEX "${HEX_LENGTH} - 2")

    foreach(INDEX RANGE 0 ${LAST_INDEX} 2)
        string(SUBSTRING "${FILE_CONTENTS}" ${INDEX} 2 BYTE)
        if(LINE_BYTES EQUAL 0)
            string(APPEND HEX_ARRAY "    ")
        endif()
        string(APPEND HEX_ARRAY "0x${BYTE}")
        math(EXPR REMAINING "${LAST_INDEX} - ${INDEX}")
        if(REMAINING GREATER 0)
            string(APPEND HEX_ARRAY ", ")
        endif()
        math(EXPR LINE_BYTES "${LINE_BYTES} + 1")
        if(LINE_BYTES EQUAL 16)
            string(APPEND HEX_ARRAY "\n")
            set(LINE_BYTES 0)
        endif()
    endforeach()
endif()

# Generate C++ source
set(CPP_CONTENT "// Auto-generated embedded resource
// Source: ${INPUT_FILE}
// Virtual path: ${VIRTUAL_PATH}

#include \"mgfx_resources.h\"
#include <cstddef>
#include <span>

namespace {

static const unsigned char ${RESOURCE_ID}_data[] = {${HEX_ARRAY}
};

static constexpr size_t ${RESOURCE_ID}_size = ${FILE_SIZE};

// Auto-registration at static init time
struct ${RESOURCE_ID}_registrar {
    ${RESOURCE_ID}_registrar() {
        mgfx::ResourceManager::registerEmbedded(
            \"${VIRTUAL_PATH}\",
            std::span<const std::byte>(
                reinterpret_cast<const std::byte*>(${RESOURCE_ID}_data),
                ${RESOURCE_ID}_size
            )
        );
    }
} ${RESOURCE_ID}_registrar_instance;

} // namespace
")

file(WRITE "${OUTPUT_FILE}" "${CPP_CONTENT}")
message(STATUS "Embedded resource: ${VIRTUAL_PATH} (${FILE_SIZE} bytes)")
