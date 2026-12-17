#pragma once

#include <string_view>

namespace mgfx_cli {

void printCapabilities(bool json);
void enableJsonDiagnostics();
bool jsonDiagnostics();
std::string_view lastDiagnostic();
void clearDiagnostic();

void report(std::string_view code, std::string_view message, std::string_view file = {},
            int line = 0, int frame = 0, std::string_view stack = {});
void scriptError(std::string_view message, std::string_view stack, std::string_view entry, int frame = 0);

} // namespace mgfx_cli
