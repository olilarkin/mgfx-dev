#include "mgfx_resources.h"
#include "mgfx_resources_bundle.h"

#include <format>

#ifdef MGFX_HAS_SVG
#include "mgfx_svg.h"
#include "modules/svg/include/SkSVGDOM.h"
#include "include/core/SkStream.h"
#endif

#include "include/codec/SkCodec.h"
#include "include/codec/SkPngDecoder.h"
#include "include/codec/SkJpegDecoder.h"
#include "include/codec/SkGifDecoder.h"
#include "include/codec/SkBmpDecoder.h"
#include "include/codec/SkIcoDecoder.h"
#include "include/core/SkData.h"
#include "include/core/SkImage.h"
#include "include/core/SkTypeface.h"
#include "include/core/SkFontMgr.h"

// Platform-specific font manager for typeface loading
#if defined(__APPLE__)
#include "include/ports/SkFontMgr_mac_ct.h"
#elif defined(_WIN32)
#include "include/ports/SkTypeface_win.h"
#elif defined(__linux__)
#include "include/ports/SkFontMgr_fontconfig.h"
#include "include/core/SkFontScanner.h"
#include <fontconfig/fontconfig.h>
#endif
#include "include/ports/SkFontMgr_empty.h"

#include <cstddef>
#include <filesystem>
#include <mutex>
#include <shared_mutex>
#include <span>
#include <unordered_map>

namespace mgfx {

namespace {

// Global registry of embedded resources
struct EmbeddedResource {
    const void* data;
    size_t size;
};

class EmbeddedRegistry {
public:
    static EmbeddedRegistry& instance() {
        static EmbeddedRegistry registry;
        return registry;
    }

    void registerResource(const char* path, std::span<const std::byte> data) {
        std::lock_guard<std::mutex> lock(mutex_);
        resources_[path] = {data.data(), data.size()};
    }

    sk_sp<SkData> load(const std::string& path) const {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = resources_.find(path);
        if (it != resources_.end()) {
            // Use MakeWithoutCopy since embedded data is static
            return SkData::MakeWithoutCopy(it->second.data, it->second.size);
        }
        return nullptr;
    }

    bool has(const std::string& path) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return resources_.find(path) != resources_.end();
    }

private:
    EmbeddedRegistry() = default;
    mutable std::mutex mutex_;
    std::unordered_map<std::string, EmbeddedResource> resources_;
};

// Ensure decoders are registered once
void ensureDecodersRegistered() {
    static std::once_flag flag;
    std::call_once(flag, []() {
        SkCodecs::Register(SkPngDecoder::Decoder());
        SkCodecs::Register(SkJpegDecoder::Decoder());
        SkCodecs::Register(SkGifDecoder::Decoder());
        SkCodecs::Register(SkBmpDecoder::Decoder());
        SkCodecs::Register(SkIcoDecoder::Decoder());
    });
}

// Strip "res://" prefix from virtual path
std::string stripPrefix(std::string_view path) {
    constexpr std::string_view prefix = "res://";
    if (path.substr(0, prefix.size()) == prefix) {
        return std::string(path.substr(prefix.size()));
    }
    return std::string(path);
}

} // namespace

struct ResourceManager::Impl {
    std::string basePath;
    mutable std::shared_mutex cacheMutex;
    std::unordered_map<std::string, sk_sp<SkImage>> imageCache;
    std::unordered_map<std::string, sk_sp<SkTypeface>> typefaceCache;
#ifdef MGFX_HAS_SVG
    std::unordered_map<std::string, sk_sp<SkSVGDOM>> svgCache;
#endif

    Impl(const std::string& base) : basePath(base) {
        ensureDecodersRegistered();

        // Default to current directory if empty
        if (basePath.empty()) {
            basePath = ".";
        }
    }

    sk_sp<SkData> loadData(std::string_view virtualPath) const {
        std::string path(virtualPath);
        std::string relativePath = stripPrefix(virtualPath);

        // 1. Try embedded resources first
        if (auto data = EmbeddedRegistry::instance().load(path)) {
            return data;
        }

        // 2. Try macOS/iOS app bundle (if running in a bundle)
        if (bundle::isRunningInBundle()) {
            std::string bundlePath = bundle::resolvePathInBundle(relativePath);
            if (!bundlePath.empty()) {
                return SkData::MakeFromFileName(bundlePath.c_str());
            }
        }

        // 3. Try file system relative to basePath
        std::filesystem::path fsPath = std::filesystem::path(basePath) / relativePath;
        if (std::filesystem::exists(fsPath)) {
            return SkData::MakeFromFileName(fsPath.string().c_str());
        }

        // 4. Try relative to current directory (fallback)
        if (std::filesystem::exists(relativePath)) {
            return SkData::MakeFromFileName(relativePath.c_str());
        }

        return nullptr;
    }

    sk_sp<SkImage> loadImage(std::string_view path) {
        std::string pathStr(path);

        // Check cache first (shared lock)
        {
            std::shared_lock<std::shared_mutex> lock(cacheMutex);
            auto it = imageCache.find(pathStr);
            if (it != imageCache.end()) {
                return it->second;
            }
        }

        // Load data
        sk_sp<SkData> data = loadData(path);
        if (!data) {
            return nullptr;
        }

        // Create deferred image (lazy decode)
        sk_sp<SkImage> image = SkImages::DeferredFromEncodedData(data);

        // Cache result (exclusive lock)
        if (image) {
            std::unique_lock<std::shared_mutex> lock(cacheMutex);
            imageCache[pathStr] = image;
        }

        return image;
    }

    sk_sp<SkTypeface> loadTypeface(std::string_view path) {
        std::string pathStr(path);

        // Check cache first (shared lock)
        {
            std::shared_lock<std::shared_mutex> lock(cacheMutex);
            auto it = typefaceCache.find(pathStr);
            if (it != typefaceCache.end()) {
                return it->second;
            }
        }

        // Load data
        sk_sp<SkData> data = loadData(path);
        if (!data) {
            return nullptr;
        }

        // Create typeface from data using font manager
#if defined(__APPLE__)
        auto fontMgr = SkFontMgr_New_CoreText(nullptr);
#elif defined(_WIN32)
        auto fontMgr = SkFontMgr_New_DirectWrite();
#elif defined(__linux__)
        sk_sp<SkFontMgr> fontMgr;
        // Initialize Fontconfig explicitly to avoid crashes
        if (FcInit()) {
            FcConfig* config = FcConfigGetCurrent();
            if (config) {
                fontMgr = SkFontMgr_New_FontConfig(config, nullptr);
            }
        }
        if (!fontMgr) {
            fontMgr = SkFontMgr_New_Custom_Empty();
        }
#else
        auto fontMgr = SkFontMgr_New_Custom_Empty();
#endif
        sk_sp<SkTypeface> typeface = fontMgr->makeFromData(data);

        // Cache result (exclusive lock)
        if (typeface) {
            std::unique_lock<std::shared_mutex> lock(cacheMutex);
            typefaceCache[pathStr] = typeface;
        }

        return typeface;
    }

    bool isImageCached(std::string_view path) const {
        std::shared_lock<std::shared_mutex> lock(cacheMutex);
        return imageCache.find(std::string(path)) != imageCache.end();
    }

    void clearCache() {
        std::unique_lock<std::shared_mutex> lock(cacheMutex);
        imageCache.clear();
        typefaceCache.clear();
#ifdef MGFX_HAS_SVG
        svgCache.clear();
#endif
    }

    void evict(std::string_view path) {
        std::unique_lock<std::shared_mutex> lock(cacheMutex);
        imageCache.erase(std::string(path));
    }

    size_t cacheCount() const {
        std::shared_lock<std::shared_mutex> lock(cacheMutex);
        return imageCache.size();
    }

    std::string resolvePath(std::string_view virtualPath) const {
        std::string relativePath = stripPrefix(virtualPath);

        // Check embedded first
        if (EmbeddedRegistry::instance().has(std::string(virtualPath))) {
            return "[embedded]";
        }

        // Check bundle
        if (bundle::isRunningInBundle()) {
            std::string bundlePath = bundle::resolvePathInBundle(relativePath);
            if (!bundlePath.empty()) {
                return bundlePath;
            }
        }

        // Check file system
        std::filesystem::path fsPath = std::filesystem::path(basePath) / relativePath;
        if (std::filesystem::exists(fsPath)) {
            return fsPath.string();
        }

        // Check relative
        if (std::filesystem::exists(relativePath)) {
            return relativePath;
        }

        return "";
    }
};

// === ScaledImage Implementation ===

SkImage* ScaledImage::get() const {
    return image.get();
}

int ScaledImage::width() const {
    return image ? static_cast<int>(image->width() / scale) : 0;
}

int ScaledImage::height() const {
    return image ? static_cast<int>(image->height() / scale) : 0;
}

// === ResourceManager Implementation ===

ResourceManager::ResourceManager(const std::string& basePath)
    : impl_(std::make_unique<Impl>(basePath)) {}

ResourceManager::~ResourceManager() = default;

ResourceManager::ResourceManager(ResourceManager&&) noexcept = default;
ResourceManager& ResourceManager::operator=(ResourceManager&&) noexcept = default;

sk_sp<SkImage> ResourceManager::loadImage(std::string_view path) {
    return impl_->loadImage(path);
}

sk_sp<SkTypeface> ResourceManager::loadTypeface(std::string_view path) {
    return impl_->loadTypeface(path);
}

std::string ResourceManager::loadString(std::string_view path) {
    sk_sp<SkData> data = impl_->loadData(path);
    if (!data) {
        return "";
    }
    return std::string(static_cast<const char*>(data->data()), data->size());
}

bool ResourceManager::exists(std::string_view path) const {
    return !impl_->resolvePath(path).empty();
}

ScaledImage ResourceManager::loadScaledImage(std::string_view path, float displayScale) {
    // If high DPI, try loading @2x variant first
    if (displayScale >= 1.5f) {
        std::string pathStr(path);

        // Find the extension
        auto dotPos = pathStr.rfind('.');
        if (dotPos != std::string::npos) {
            // Construct @2x path: "res://img/knob.png" -> "res://img/knob@2x.png"
            auto path2x = std::format("{}@2x{}", pathStr.substr(0, dotPos), pathStr.substr(dotPos));

            // Try loading @2x variant
            auto image2x = impl_->loadImage(path2x);
            if (image2x) {
                return ScaledImage{std::move(image2x), 2.0f};
            }
        }
    }

    // Fall back to 1x image
    auto image = impl_->loadImage(path);
    return ScaledImage{std::move(image), 1.0f};
}

#ifdef MGFX_HAS_SVG
SVGDocument ResourceManager::loadSVG(std::string_view path) {
    std::string pathStr(path);

    // Check cache first (shared lock)
    {
        std::shared_lock<std::shared_mutex> lock(impl_->cacheMutex);
        auto it = impl_->svgCache.find(pathStr);
        if (it != impl_->svgCache.end()) {
            return SVGDocument(it->second);  // Create wrapper around cached DOM
        }
    }

    // Load data
    sk_sp<SkData> data = impl_->loadData(path);
    if (!data) {
        return SVGDocument();
    }

    // Parse SVG
    SkMemoryStream stream(data->data(), data->size());
    sk_sp<SkSVGDOM> dom = SkSVGDOM::MakeFromStream(stream);

    // Cache result (exclusive lock)
    if (dom) {
        std::unique_lock<std::shared_mutex> lock(impl_->cacheMutex);
        impl_->svgCache[pathStr] = dom;
    }

    return SVGDocument(std::move(dom));
}

bool ResourceManager::isSVGCached(std::string_view path) const {
    std::shared_lock<std::shared_mutex> lock(impl_->cacheMutex);
    return impl_->svgCache.find(std::string(path)) != impl_->svgCache.end();
}

void ResourceManager::evictSVG(std::string_view path) {
    std::unique_lock<std::shared_mutex> lock(impl_->cacheMutex);
    impl_->svgCache.erase(std::string(path));
}
#endif

bool ResourceManager::isImageCached(std::string_view path) const {
    return impl_->isImageCached(path);
}

void ResourceManager::clearCache() {
    impl_->clearCache();
}

void ResourceManager::evict(std::string_view path) {
    impl_->evict(path);
}

size_t ResourceManager::cacheCount() const {
    return impl_->cacheCount();
}

void ResourceManager::setBasePath(const std::string& basePath) {
    impl_->basePath = basePath.empty() ? "." : basePath;
}

std::string ResourceManager::basePath() const {
    return impl_->basePath;
}

std::string ResourceManager::resolvePath(std::string_view virtualPath) const {
    return impl_->resolvePath(virtualPath);
}

void ResourceManager::registerEmbedded(const char* virtualPath, std::span<const std::byte> data) {
    EmbeddedRegistry::instance().registerResource(virtualPath, data);
}

} // namespace mgfx
