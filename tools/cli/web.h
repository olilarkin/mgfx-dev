#pragma once

#include "project.h"

namespace mgfx_cli {
// Whether this build of the CLI carries the browser runtime.
bool hasWebRuntime();

// Write a page that runs the project in a browser: one self-contained file if
// `output` ends in .html, otherwise a folder to put on a web server.
void writeWeb(const fs::path& output, const std::string& entry, const std::string& title, const Files& files);
}
