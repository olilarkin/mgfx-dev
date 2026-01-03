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

# Read binary file
file(READ "${INPUT_FILE}" FILE_CONTENTS HEX)

# Get file size
file(SIZE "${INPUT_FILE}" FILE_SIZE)

# Convert hex to C array format (0x00, 0x01, ...)
string(LENGTH "${FILE_CONTENTS}" HEX_LENGTH)
set(HEX_ARRAY "")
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

# Generate valid C identifier from virtual path
string(MAKE_C_IDENTIFIER "${VIRTUAL_PATH}" RESOURCE_ID)

# Generate C++ source
set(CPP_CONTENT "// Auto-generated embedded resource
// Source: ${INPUT_FILE}
// Virtual path: ${VIRTUAL_PATH}

#include \"mgfx_resources.h\"

namespace {

static const unsigned char ${RESOURCE_ID}_data[] = {
${HEX_ARRAY}
};

static const size_t ${RESOURCE_ID}_size = ${FILE_SIZE};

// Auto-registration at static init time
struct ${RESOURCE_ID}_registrar {
    ${RESOURCE_ID}_registrar() {
        mgfx::ResourceManager::registerEmbedded(
            \"${VIRTUAL_PATH}\",
            ${RESOURCE_ID}_data,
            ${RESOURCE_ID}_size
        );
    }
} ${RESOURCE_ID}_registrar_instance;

} // namespace
")

file(WRITE "${OUTPUT_FILE}" "${CPP_CONTENT}")
message(STATUS "Embedded resource: ${VIRTUAL_PATH} (${FILE_SIZE} bytes)")
