// Platform-specific bundle resource support (internal header)
#pragma once

#include <string>
#include <string_view>

namespace mgfx {
namespace bundle {

#ifdef __APPLE__
// Resolve a relative path to an absolute path within the app bundle
// Returns empty string if not found or not running in a bundle
std::string resolvePathInBundle(std::string_view relativePath);

// Check if running from a .app bundle
bool isRunningInBundle();

// Get the bundle's Resources directory path
std::string bundleResourcePath();
#else
// Stub implementations for non-Apple platforms
inline std::string resolvePathInBundle(std::string_view) { return ""; }
inline bool isRunningInBundle() { return false; }
inline std::string bundleResourcePath() { return ""; }
#endif

} // namespace bundle
} // namespace mgfx
