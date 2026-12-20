#pragma once

#include <SDL3/SDL_process.h>
#include <SDL3/SDL_stdinc.h>
#include <stdexcept>
#include <string>

namespace mgfx_cli {
struct ToolResult {
    int status;
    std::string output;
};

// Keep tool output out of the CLI's stdout and JSON diagnostics streams.
inline ToolResult runTool(const char** args, const char* unavailable) {
    auto props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    auto process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!process) throw std::runtime_error(unavailable);
    int status = -1;
    auto buffer = static_cast<char*>(SDL_ReadProcess(process, nullptr, &status));
    SDL_DestroyProcess(process);
    ToolResult result{status, buffer ? buffer : ""};
    SDL_free(buffer);
    return result;
}
} // namespace mgfx_cli
