#pragma once

#include <filesystem>

namespace jsengine { class Context; }
namespace mgfx {
class ResourceManager;

// The host sets the resource manager and script directory after creating the JS context.
void registerFetchBindings(jsengine::Context&, ResourceManager**, const std::filesystem::path*);
}
