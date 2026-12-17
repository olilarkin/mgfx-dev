#pragma once
#include <cstdio>
#include <stdexcept>
#include <string>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace mgfx_cli {

// Reserve the original stdout for replies, including when a native binding
// writes through printf. Only used by commands that own the entire process.
class ProtocolOutput {
    FILE* stream = nullptr;
public:
    ProtocolOutput() {
        std::fflush(stdout);
#ifdef _WIN32
        int fd = _dup(_fileno(stdout));
        if (fd >= 0 && _dup2(_fileno(stderr), _fileno(stdout)) >= 0) stream = _fdopen(fd, "w");
#else
        int fd = dup(fileno(stdout));
        if (fd >= 0 && dup2(fileno(stderr), fileno(stdout)) >= 0) stream = fdopen(fd, "w");
#endif
        if (!stream) throw std::runtime_error("Cannot reserve stdout");
    }
    ~ProtocolOutput() { std::fclose(stream); }
    ProtocolOutput(const ProtocolOutput&) = delete;
    ProtocolOutput& operator=(const ProtocolOutput&) = delete;
    void send(const std::string& line) {
        if (std::fprintf(stream, "%s\n", line.c_str()) < 0 || std::fflush(stream))
            throw std::runtime_error("Cannot write reply");
    }
};
}
