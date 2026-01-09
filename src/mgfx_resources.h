#pragma once

/**
 * @defgroup Resources Resource Management
 * @brief Loading and caching of images, fonts, and SVG documents
 *
 * The Resources module provides a unified resource loading system with:
 * - Virtual path support (`res://` scheme)
 * - Automatic HiDPI image variants (@2x)
 * - Image caching
 * - Font registration
 * - SVG document loading
 *
 * @see mgfx::ResourceManager
 * @see mgfx::ScaledImage
 */

#include "mgfx_types.h"
#include "include/core/SkRefCnt.h"
#include "include/core/SkImage.h"  // Full include needed for sk_sp<SkImage>

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>

// Forward declarations
class SkTypeface;

namespace mgfx {

#ifdef MGFX_HAS_SVG
class SVGDocument;
#endif

/**
 * Image with associated metadata for HiDPI support.
 */
struct MGFX_API ScaledImage {
    sk_sp<SkImage> image;
    float scale = 1.0f;  // 1.0 for @1x, 2.0 for @2x, etc.

    explicit operator bool() const { return image != nullptr; }
    SkImage* get() const;

    // Logical dimensions (for layout purposes)
    int width() const;
    int height() const;
};

/**
 * Resource manager for loading and caching images, fonts, and other assets.
 *
 * Supports multiple loading strategies:
 * - File system (development)
 * - Embedded resources (distribution)
 * - macOS bundle resources
 * - Emscripten preloaded files
 *
 * Virtual path scheme: "res://images/logo.png" works uniformly across all backends.
 */
class MGFX_API ResourceManager {
public:
    /**
     * Create a resource manager.
     * @param basePath Base directory for file-based resource loading.
     *                 If empty, uses current working directory.
     */
    explicit ResourceManager(const std::string& basePath = "");
    ~ResourceManager();

    // Non-copyable
    ResourceManager(const ResourceManager&) = delete;
    ResourceManager& operator=(const ResourceManager&) = delete;

    // Movable
    ResourceManager(ResourceManager&&) noexcept;
    ResourceManager& operator=(ResourceManager&&) noexcept;

    /**
     * Load an image from a virtual path.
     *
     * Path format: "res://path/to/image.png"
     * Supported formats: PNG, JPEG, GIF, BMP, ICO
     *
     * Images are cached after first load. Returns nullptr if loading fails.
     *
     * @param path Virtual path starting with "res://"
     * @return Loaded image, or nullptr on failure
     */
    sk_sp<SkImage> loadImage(std::string_view path);

    /**
     * Load an image with automatic HiDPI variant selection.
     *
     * If displayScale >= 2 and a @2x variant exists, loads the @2x image.
     * For "res://img/knob.png" with scale 2.0, tries "res://img/knob@2x.png" first.
     *
     * The returned ScaledImage contains the actual scale factor of the loaded image,
     * which should be used when drawing to ensure correct sizing.
     *
     * @param path Virtual path starting with "res://"
     * @param displayScale Current display scale factor (1.0 = standard, 2.0 = Retina)
     * @return ScaledImage with the image and its scale factor
     */
    ScaledImage loadScaledImage(std::string_view path, float displayScale);

#ifdef MGFX_HAS_SVG
    /**
     * Load an SVG document from a virtual path.
     *
     * Path format: "res://path/to/icon.svg"
     *
     * SVG documents are cached after first load. The cached SVGDocument
     * shares the underlying SkSVGDOM, so container size can still be set
     * per-use via setContainerSize().
     *
     * @param path Virtual path starting with "res://"
     * @return Loaded SVGDocument, or empty document on failure
     */
    SVGDocument loadSVG(std::string_view path);
#endif

    /**
     * Load a typeface (font) from a virtual path.
     *
     * Path format: "res://fonts/MyFont.ttf"
     * Supported formats: TTF, OTF, TTC
     *
     * Typefaces are cached after first load. Returns nullptr if loading fails.
     *
     * @param path Virtual path starting with "res://"
     * @return Loaded typeface, or nullptr on failure
     */
    sk_sp<SkTypeface> loadTypeface(std::string_view path);

    /**
     * Load raw text content from a virtual path.
     *
     * Useful for loading shader source, config files, etc.
     * Not cached - loads fresh each time.
     *
     * @param path Virtual path starting with "res://"
     * @return File contents as string, or empty string on failure
     */
    std::string loadString(std::string_view path);

    /**
     * Check if a resource exists at the given path.
     *
     * @param path Virtual path starting with "res://"
     * @return true if the resource exists (embedded, bundle, or filesystem)
     */
    bool exists(std::string_view path) const;

    /**
     * Check if an image is already in the cache.
     * @param path Virtual path
     * @return true if the image is cached
     */
    bool isImageCached(std::string_view path) const;

#ifdef MGFX_HAS_SVG
    /**
     * Check if an SVG is already in the cache.
     * @param path Virtual path
     * @return true if the SVG is cached
     */
    bool isSVGCached(std::string_view path) const;

    /**
     * Remove a specific SVG from the cache.
     * @param path Virtual path of SVG to evict
     */
    void evictSVG(std::string_view path);
#endif

    /**
     * Clear all cached resources.
     */
    void clearCache();

    /**
     * Remove a specific resource from the cache.
     * @param path Virtual path of resource to evict
     */
    void evict(std::string_view path);

    /**
     * Get the number of cached images.
     */
    size_t cacheCount() const;

    /**
     * Set the base path for file-based resource loading.
     * @param basePath New base directory path
     */
    void setBasePath(const std::string& basePath);

    /**
     * Get the current base path.
     */
    std::string basePath() const;

    /**
     * Resolve a virtual path to an actual file system path.
     * Useful for debugging.
     * @param virtualPath Path starting with "res://"
     * @return Resolved file system path, or empty string if not resolvable
     */
    std::string resolvePath(std::string_view virtualPath) const;

    /**
     * Register an embedded resource.
     * Called by auto-generated code from mgfx_embed_resources() CMake function.
     *
     * @param virtualPath Virtual path (e.g., "res://images/logo.png")
     * @param data Span of embedded data (must remain valid for program lifetime)
     */
    static void registerEmbedded(const char* virtualPath, std::span<const std::byte> data);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
