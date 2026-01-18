#include "mgfx_resources.h"
#include "mgfx_resources_bundle.h"
#include "mgfx_shader.h"
#include "mgfx_audio_decode.h"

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
#include "include/effects/SkRuntimeEffect.h"

// Platform-specific font manager for typeface loading
#if defined(__APPLE__)
#include "include/ports/SkFontMgr_mac_ct.h"
#elif defined(_WIN32)
#include "include/ports/SkTypeface_win.h"
#elif defined(__linux__)
// Linux: Use empty font manager to avoid Fontconfig ABI compatibility issues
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

// Cached shader entry: compiled effect + shader type
struct CachedShader {
    sk_sp<SkRuntimeEffect> effect;
    ShaderType type;
};

struct ResourceManager::Impl {
    std::string basePath;
    mutable std::shared_mutex cacheMutex;
    std::unordered_map<std::string, sk_sp<SkImage>> imageCache;
    std::unordered_map<std::string, sk_sp<SkTypeface>> typefaceCache;
    std::unordered_map<std::string, CachedShader> shaderCache;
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
#else
        // Linux and other platforms: Use empty font manager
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
        shaderCache.clear();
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

struct ScaledImage::Impl {
    sk_sp<SkImage> image;
    float scale = 1.0f;
};

ScaledImage::ScaledImage() : impl_(std::make_unique<Impl>()) {}

ScaledImage::~ScaledImage() = default;

ScaledImage::ScaledImage(const ScaledImage& other)
    : impl_(std::make_unique<Impl>(*other.impl_)) {}

ScaledImage& ScaledImage::operator=(const ScaledImage& other) {
    if (this != &other) {
        impl_ = std::make_unique<Impl>(*other.impl_);
    }
    return *this;
}

ScaledImage::ScaledImage(ScaledImage&& other) noexcept = default;
ScaledImage& ScaledImage::operator=(ScaledImage&& other) noexcept = default;

// Private constructor used by ResourceManager
ScaledImage::ScaledImage(SkImage* img, float s)
    : impl_(std::make_unique<Impl>()) {
    if (img) {
        // Create sk_sp from raw pointer, incrementing refcount
        impl_->image = sk_ref_sp(img);
    }
    impl_->scale = s;
}

ScaledImage::operator bool() const {
    return impl_ && impl_->image != nullptr;
}

SkImage* ScaledImage::get() const {
    return impl_ ? impl_->image.get() : nullptr;
}

const sk_sp<SkImage>& ScaledImage::skImage() const {
    static sk_sp<SkImage> empty;
    return impl_ ? impl_->image : empty;
}

sk_sp<SkImage>& ScaledImage::skImage() {
    static sk_sp<SkImage> empty;
    return impl_ ? impl_->image : empty;
}

float ScaledImage::scale() const {
    return impl_ ? impl_->scale : 1.0f;
}

void ScaledImage::setScale(float s) {
    if (impl_) {
        impl_->scale = s;
    }
}

int ScaledImage::width() const {
    return (impl_ && impl_->image) ? static_cast<int>(impl_->image->width() / impl_->scale) : 0;
}

int ScaledImage::height() const {
    return (impl_ && impl_->image) ? static_cast<int>(impl_->image->height() / impl_->scale) : 0;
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

sk_sp<SkData> ResourceManager::loadData(std::string_view path) {
    return impl_->loadData(path);
}

Result<RuntimeShader> ResourceManager::loadShader(std::string_view path, ShaderType type) {
    std::string pathStr(path);

    // Check cache first (shared lock)
    {
        std::shared_lock<std::shared_mutex> lock(impl_->cacheMutex);
        auto it = impl_->shaderCache.find(pathStr);
        if (it != impl_->shaderCache.end()) {
            // Return a new RuntimeShader wrapping the cached effect
            return {RuntimeShader::FromEffect(it->second.effect), ""};
        }
    }

    // Load shader source
    std::string source = loadString(path);
    if (source.empty()) {
        return {std::nullopt, std::string("Failed to load shader source: ") + pathStr};
    }

    // Compile based on type
    sk_sp<SkRuntimeEffect> effect;
    SkString errorText;

    switch (type) {
        case ShaderType::Shader: {
            auto result = SkRuntimeEffect::MakeForShader(SkString(source.c_str()));
            effect = result.effect;
            errorText = result.errorText;
            break;
        }
        case ShaderType::ColorFilter: {
            auto result = SkRuntimeEffect::MakeForColorFilter(SkString(source.c_str()));
            effect = result.effect;
            errorText = result.errorText;
            break;
        }
        case ShaderType::Blender: {
            auto result = SkRuntimeEffect::MakeForBlender(SkString(source.c_str()));
            effect = result.effect;
            errorText = result.errorText;
            break;
        }
    }

    if (!effect) {
        return {std::nullopt, std::string("Shader compilation error: ") + errorText.c_str()};
    }

    // Cache the compiled effect (exclusive lock)
    {
        std::unique_lock<std::shared_mutex> lock(impl_->cacheMutex);
        impl_->shaderCache[pathStr] = {effect, type};
    }

    return {RuntimeShader::FromEffect(effect), ""};
}

bool ResourceManager::isShaderCached(std::string_view path) const {
    std::shared_lock<std::shared_mutex> lock(impl_->cacheMutex);
    return impl_->shaderCache.find(std::string(path)) != impl_->shaderCache.end();
}

void ResourceManager::evictShader(std::string_view path) {
    std::unique_lock<std::shared_mutex> lock(impl_->cacheMutex);
    impl_->shaderCache.erase(std::string(path));
}

AudioData ResourceManager::loadAudio(std::string_view path) {
    // Load raw data
    sk_sp<SkData> data = impl_->loadData(path);
    if (!data) {
        return AudioData{};
    }

    // Extract file extension from path
    std::string pathStr(path);
    std::string extension;
    auto dotPos = pathStr.rfind('.');
    if (dotPos != std::string::npos) {
        extension = pathStr.substr(dotPos);
    }

    // Decode based on extension
    return audio::decode(data->data(), data->size(), extension);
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
                // Use private constructor with raw pointer
                return ScaledImage(image2x.get(), 2.0f);
            }
        }
    }

    // Fall back to 1x image
    auto image = impl_->loadImage(path);
    return ScaledImage(image.get(), 1.0f);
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
