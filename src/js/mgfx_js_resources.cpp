#include "mgfx_js_internal.h"

#ifdef MGFX_HAS_JS

#include "mgfx_fonts.h"
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkData.h"
#include "include/core/SkImage.h"
#include "include/core/SkShader.h"
#include "include/core/SkStream.h"
#include "include/core/SkSurface.h"
#include "include/encode/SkJpegEncoder.h"
#include "include/encode/SkPngEncoder.h"

#include <SDL3/SDL.h>
#include <choc/memory/choc_Base64.h>
#ifdef MGFX_HAS_VIDEO
#include "mgfx_video.h"
#endif
#ifdef MGFX_HAS_CAMERA
#include "mgfx_camera.h"
#include "mgfx_graphite.h"
#include "include/gpu/graphite/BackendTexture.h"
#include "include/gpu/graphite/Image.h"
#include "include/gpu/graphite/Recorder.h"
#include "include/gpu/graphite/dawn/DawnGraphiteTypes.h"
#include "include/core/SkColorSpace.h"
#endif

namespace mgfx {
using namespace js_detail;

// Helper to create a new Image JS object with private data
jsengine::Value JsContext::Impl::createImageObject(jsengine::Context& c, ImageInfo* image) {
    auto obj = c.newInstance(imageClass);
    obj.setPrivateData(image);
    return obj;
}

void JsContext::Impl::registerImageBindings()
{
    auto& ctx = *jsContext;
#ifdef MGFX_HAS_VIDEO
    // Keep a single drawable Image per player. Its JS finalizer owns the decoder
    // and the latest frame, just as a regular Image owns its decoded pixels.
    struct Movie {
        ImageInfo image;
        VideoPlayer player;
    };
    auto movies = std::make_shared<std::unordered_map<void*, std::unique_ptr<Movie>>>();
    auto movieClass = ctx.registerClass("VideoFrame", [movies](void* data) { movies->erase(data); });
    registerFunc(ctx, "_video_create", [movies, movieClass](jsengine::Context& c, jsengine::Value, auto) {
        auto movie = std::make_unique<Movie>();
        auto* key = &movie->image;
        auto obj = c.newInstance(movieClass);
        obj.setPrivateData(key);
        movies->emplace(key, std::move(movie));
        return obj;
    });
    registerFunc(ctx, "_video", [this, movies](jsengine::Context& c, jsengine::Value, auto args) {
        auto it = movies->find(args.empty() ? nullptr : args[0].getPrivateData());
        if (it == movies->end()) return c.undefined();
        auto& [image, player] = *it->second;
        const auto method = getArgStr(args, 1);
        if (method == "open") {
            const auto path = getArgStr(args, 2);
            auto file = (basePath_ / std::u8string(path.begin(), path.end())).u8string();
            image = {};
            return c.boolean(player.open(std::string(file.begin(), file.end()), getArg<bool>(args, 3, true)));
        }
        if (method == "update") {
            if (!player.update()) return c.boolean(false);
            image.image = sk_ref_sp(player.frame());
            image.width = image.image->width();
            image.height = image.image->height();
            image.complete = true;
            return c.boolean(true);
        }
        if (method == "error") return c.string(player.error());
        if (method == "paused") return c.boolean(player.isPaused());
        if (method == "ended") return c.boolean(player.ended());
        if (method == "position") return c.number(player.position());
        if (method == "duration") return c.number(player.duration());
        if (method == "seek") return c.boolean(player.seek(getArg<double>(args, 2, 0)));
        if (method == "play") player.play();
        else if (method == "pause") player.pause();
        else if (method == "loop") player.setLooping(getArg<bool>(args, 2, false));
        else if (method == "volume") player.setVolume(getArg<double>(args, 2, 1));
        else if (method == "close") {
            player.close();
            image = {};
        }
        return c.undefined();
    });
#endif
    // Create an image object and return it
    registerFunc(ctx, "_image_create", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return createImageObject(c, new ImageInfo());
    });

    // Set image source (path) and trigger loading
    registerFunc(ctx, "_image_setSrc", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>();
        if (!info) return c.undefined();

        info->complete = false;
        info->image = nullptr;
        info->width = info->height = 0;
        if (args.size() > 1 && args[1].isArrayBuffer()) {
            size_t size = 0;
            auto* bytes = args[1].getArrayBufferData(&size);
            if (bytes && size)
                info->image = SkImages::DeferredFromEncodedData(SkData::MakeWithCopy(bytes, size));
        } else if (resourceManager) {
            info->path = getArgStr(args, 1, "");
            if (!info->path.empty()) info->image = resourceManager->loadImage(info->path);
        }
        if (info->image) {
            info->width = info->image->width();
            info->height = info->image->height();
            info->complete = true;
        }

        return c.undefined();
    });

    // Get image width
    registerFunc(ctx, "_image_getWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>()) {
            return c.number(info->width);
        }
        return c.number(0);
    });

    // Get image height
    registerFunc(ctx, "_image_getHeight", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>()) {
            return c.number(info->height);
        }
        return c.number(0);
    });

    // Get image naturalWidth
    registerFunc(ctx, "_image_getNaturalWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>()) {
            return c.number(info->width);
        }
        return c.number(0);
    });

    // Get image naturalHeight
    registerFunc(ctx, "_image_getNaturalHeight", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>()) {
            return c.number(info->height);
        }
        return c.number(0);
    });

    // Get image complete status
    registerFunc(ctx, "_image_isComplete", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>()) {
            return c.boolean(info->complete);
        }
        return c.boolean(false);
    });

    // Destroy image - no-op, GC handles cleanup via finalizer
    registerFunc(ctx, "_image_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.undefined();
    });

    // A persistent canvas can be used as an image source between frames.
    registerFunc(ctx, "_canvas_createSurface", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        int w = getArg<int>(args, 0, 0), h = getArg<int>(args, 1, 0);
        if (w <= 0 || h <= 0 || int64_t(w) * h > maxCanvasPixels) return c.undefined();
        auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(w, h));
        if (!surface) return c.undefined();
        auto info = std::make_unique<Surface>();
        info->surface = std::move(surface);
        info->context = std::make_unique<Canvas2D>(info->surface->getCanvas());
        auto obj = c.newInstance(surfaceClass);
        auto* key = info.get();
        obj.setPrivateData(key);
        surfaces.emplace(key, std::move(info));
        return obj;
    });

    registerFunc(ctx, "_canvas_withSurface", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2 || !args[1].isFunction()) return c.undefined();
        auto it = surfaces.find(args[0].getPrivateData());
        if (it == surfaces.end()) return c.undefined();
        struct Restore {
            Canvas2D*& target;
            Canvas2D* previous;
            ~Restore() { target = previous; }
        } restore{currentCanvas, currentCanvas};
        currentCanvas = it->second->context.get();
        return args[1].call();
    });

    // Both P2D and WebGL canvas snapshots supply top-down, straight RGBA.
    registerFunc(ctx, "_canvas_pngURL", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        const int w = getArg<int>(args, 0, 0), h = getArg<int>(args, 1, 0);
        if (w <= 0 || h <= 0 || int64_t(w) * h > maxCanvasPixels || args.size() < 3 || !args[2].isArrayBuffer())
            return c.string("data:,");
        size_t bytes = 0;
        auto* data = args[2].getArrayBufferData(&bytes);
        if (!data || bytes != size_t(w) * h * 4) return c.string("data:,");
        const auto info = SkImageInfo::Make(w, h, kRGBA_8888_SkColorType, kUnpremul_SkAlphaType);
        SkPixmap map(info, data, info.minRowBytes());
        SkDynamicMemoryWStream stream;
        if (!SkPngEncoder::Encode(&stream, map, {})) return c.string("data:,");
        const auto png = stream.detachAsData();
        return c.string("data:image/png;base64," + choc::base64::encodeToString(png->data(), png->size()));
    });

    registerFunc(ctx, "_canvas_pixels", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        int x = getArg<int>(args, 0, 0), y = getArg<int>(args, 1, 0);
        int w = getArg<int>(args, 2, 0), h = getArg<int>(args, 3, 0);
        if (!currentCanvas || w <= 0 || h <= 0 || int64_t(w) * h > maxCanvasPixels) return c.undefined();
        size_t bytes = size_t(w) * h * 4;
        if (args.size() == 4) {
            auto pixels = currentCanvas->getImageData(x, y, w, h);
            return c.newArrayBuffer(pixels.data(), bytes);
        }
        if (args.size() >= 5 && args[4].isArrayBuffer()) {
            size_t size = 0;
            auto* data = static_cast<uint8_t*>(args[4].getArrayBufferData(&size));
            if (!data || size != bytes) return c.undefined();
            ImageData pixels(data, w, h);
            currentCanvas->putImageData(pixels, x, y, getArg<int>(args, 5, 0), getArg<int>(args, 6, 0),
                                        getArg<int>(args, 7, w), getArg<int>(args, 8, h));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_drawImage", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!currentCanvas) return c.undefined();

        auto* info = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>();
        if (!info) return c.undefined();
        auto it = surfaces.find(info);
        auto snapshot = it != surfaces.end() ? it->second->surface->makeImageSnapshot() : info->image;
        if (!snapshot) return c.undefined();
        auto numArgs = args.size();
        auto* img = snapshot.get();

        if (numArgs == 3) {
            // drawImage(img, dx, dy)
            auto dx = getArg<float>(args, 1, 0.0f);
            auto dy = getArg<float>(args, 2, 0.0f);
            currentCanvas->drawImage(img, dx, dy);
        } else if (numArgs == 5) {
            // drawImage(img, dx, dy, dWidth, dHeight)
            auto dx = getArg<float>(args, 1, 0.0f);
            auto dy = getArg<float>(args, 2, 0.0f);
            auto dw = getArg<float>(args, 3, 0.0f);
            auto dh = getArg<float>(args, 4, 0.0f);
            currentCanvas->drawImage(img, dx, dy, dw, dh);
        } else if (numArgs == 9) {
            // drawImage(img, sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight)
            auto sx = getArg<float>(args, 1, 0.0f);
            auto sy = getArg<float>(args, 2, 0.0f);
            auto sw = getArg<float>(args, 3, 0.0f);
            auto sh = getArg<float>(args, 4, 0.0f);
            auto dx = getArg<float>(args, 5, 0.0f);
            auto dy = getArg<float>(args, 6, 0.0f);
            auto dw = getArg<float>(args, 7, 0.0f);
            auto dh = getArg<float>(args, 8, 0.0f);
            currentCanvas->drawImage(img, sx, sy, sw, sh, dx, dy, dw, dh);
        }

        return c.undefined();
    });

    // Create pattern - returns pattern object
    registerFunc(ctx, "_canvas_createPattern", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* imgInfo = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>();
        auto repeatStr = getArgStr(args, 1, "repeat");

        if (!imgInfo || !imgInfo->image) {
            return c.undefined();
        }

        auto* patternInfo = new PatternInfo();
        patternInfo->image = imgInfo;  // Store reference to image
        patternInfo->repeat = repeatStr;

        return createPatternObject(c, patternInfo);
    });

    // Set fill style to pattern
    registerFunc(ctx, "_canvas_setFillStylePattern", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!currentCanvas) return c.undefined();

        auto* patInfo = args.empty() ? nullptr : args[0].getPrivateData<PatternInfo>();
        if (!patInfo || !patInfo->image || !patInfo->image->image) {
            return c.undefined();
        }

        PatternRepeat repeat = PatternRepeat::Repeat;
        if (patInfo->repeat == "repeat-x") repeat = PatternRepeat::RepeatX;
        else if (patInfo->repeat == "repeat-y") repeat = PatternRepeat::RepeatY;
        else if (patInfo->repeat == "no-repeat") repeat = PatternRepeat::NoRepeat;

        auto pattern = currentCanvas->createPattern(patInfo->image->image.get(), repeat);
        currentCanvas->setFillStyle(pattern);

        return c.undefined();
    });

    // Set stroke style to pattern
    registerFunc(ctx, "_canvas_setStrokeStylePattern", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!currentCanvas) return c.undefined();

        auto* patInfo = args.empty() ? nullptr : args[0].getPrivateData<PatternInfo>();
        if (!patInfo || !patInfo->image || !patInfo->image->image) {
            return c.undefined();
        }

        PatternRepeat repeat = PatternRepeat::Repeat;
        if (patInfo->repeat == "repeat-x") repeat = PatternRepeat::RepeatX;
        else if (patInfo->repeat == "repeat-y") repeat = PatternRepeat::RepeatY;
        else if (patInfo->repeat == "no-repeat") repeat = PatternRepeat::NoRepeat;

        auto pattern = currentCanvas->createPattern(patInfo->image->image.get(), repeat);
        currentCanvas->setStrokeStyle(pattern);

        return c.undefined();
    });

    // Destroy pattern - no-op, GC handles cleanup via finalizer
    registerFunc(ctx, "_pattern_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.undefined();
    });
}

void JsContext::Impl::setupFontEnumerationBindings()
{
    auto& ctx = *jsContext;

    // Enumerate all font families on the system
    registerFunc(ctx, "_font_enumerateFamilies", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        auto families = mgfx::enumerateFontFamilies();
        auto result = c.array();
        uint32_t idx = 0;
        for (const auto& family : families) {
            result.setProperty(idx++, c.string(family));
        }
        return result;
    });

    // Get available styles for a font family
    registerFunc(ctx, "_font_getStyles", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto family = getArgStr(args, 0, "");
        auto styles = mgfx::getFontStyles(family);
        auto result = c.array();
        uint32_t idx = 0;
        for (const auto& style : styles) {
            auto styleObj = c.object();
            styleObj.setProperty("name", c.string(style.name));
            styleObj.setProperty("weight", c.number(style.weight));
            styleObj.setProperty("width", c.number(style.width));
            styleObj.setProperty("italic", c.boolean(style.italic));
            result.setProperty(idx++, styleObj);
        }
        return result;
    });
}

#ifdef MGFX_HAS_SVG
// Helper to create a new SVG JS object with private data
jsengine::Value JsContext::Impl::createSVGObject(jsengine::Context& c, SVGDocument* doc) {
    auto obj = c.newInstance(svgClass);
    obj.setPrivateData(doc);
    return obj;
}

void JsContext::Impl::registerSVGBindings()
{
    auto& ctx = *jsContext;
    // Load SVG from string content - returns JS object with private data
    registerFunc(ctx, "_svg_loadFromString", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto svgContent = getArgStr(args, 0, "");
        if (svgContent.empty()) {
            return c.undefined();
        }

        SVGDocument doc = SVGDocument::MakeFromString(svgContent);
        if (!doc) {
            return c.undefined();
        }

        return createSVGObject(c, new SVGDocument(std::move(doc)));
    });

    // Load SVG from file path (relative to basePath) - returns JS object with private data
    registerFunc(ctx, "_svg_loadFromFile", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto path = getArgStr(args, 0, "");
        if (path.empty()) {
            return c.undefined();
        }

        // Resolve path relative to basePath
        std::filesystem::path fullPath;
        if (std::filesystem::path(path).is_absolute()) {
            fullPath = path;
        } else {
            fullPath = basePath_ / path;
        }

        // Read file content
        auto content = readFile(fullPath);
        if (!content) {
            return c.undefined();
        }

        SVGDocument doc = SVGDocument::MakeFromString(*content);
        if (!doc) {
            return c.undefined();
        }

        return createSVGObject(c, new SVGDocument(std::move(doc)));
    });

    // Get SVG intrinsic width
    registerFunc(ctx, "_svg_getWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* doc = args.empty() ? nullptr : args[0].getPrivateData<SVGDocument>();
        if (doc) {
            return c.number(doc->intrinsicWidth());
        }
        return c.number(0);
    });

    // Get SVG intrinsic height
    registerFunc(ctx, "_svg_getHeight", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* doc = args.empty() ? nullptr : args[0].getPrivateData<SVGDocument>();
        if (doc) {
            return c.number(doc->intrinsicHeight());
        }
        return c.number(0);
    });

    // Set container size for responsive SVGs
    registerFunc(ctx, "_svg_setContainerSize", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* doc = args.empty() ? nullptr : args[0].getPrivateData<SVGDocument>();
        if (doc) {
            doc->setContainerSize(
                getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f));
        }
        return c.undefined();
    });

    // Destroy is now a no-op - GC handles cleanup via finalizer
    registerFunc(ctx, "_svg_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.undefined();
    });

    // Draw SVG on canvas (with optional size)
    registerFunc(ctx, "_canvas_drawSVG", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* doc = args.empty() ? nullptr : args[0].getPrivateData<SVGDocument>();
        if (!currentCanvas || !doc) {
            return c.undefined();
        }

        float dx = getArg<float>(args, 1, 0.0f);
        float dy = getArg<float>(args, 2, 0.0f);

        // Check if width and height are provided
        if (args.size() >= 5) {
            float dWidth = getArg<float>(args, 3, 0.0f);
            float dHeight = getArg<float>(args, 4, 0.0f);
            currentCanvas->drawSVG(*doc, dx, dy, dWidth, dHeight);
        } else {
            currentCanvas->drawSVG(*doc, dx, dy);
        }
        return c.undefined();
    });
}
#endif

#ifdef MGFX_HAS_CAMERA
// Helper to create a new Camera JS object with private data
jsengine::Value JsContext::Impl::createCameraObject(jsengine::Context& c, CameraInfo* info) {
    auto obj = c.newInstance(cameraClass);
    obj.setPrivateData(info);
    return obj;
}

void JsContext::Impl::registerCameraBindings()
{
    auto& ctx = *jsContext;
    // Enumerate available cameras
    registerFunc(ctx, "_camera_enumerate", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        auto cameraList = Camera::enumerate();
        auto result = c.array();
        uint32_t idx = 0;
        for (const auto& cam : cameraList) {
            auto camObj = c.object();
            camObj.setProperty("id", c.number(static_cast<double>(cam.id)));
            camObj.setProperty("name", c.string(cam.name));
            result.setProperty(idx++, camObj);
        }
        return result;
    });

    // Create a camera object - returns JS object with private data
    registerFunc(ctx, "_camera_create", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        auto* info = new CameraInfo();
        info->camera = std::make_unique<Camera>();
        return createCameraObject(c, info);
    });

    // Open camera by device ID
    registerFunc(ctx, "_camera_open", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
        if (!info || !info->camera) {
            return c.boolean(false);
        }
        auto deviceId = getArg<int>(args, 1, 0);
        return c.boolean(info->camera->open(static_cast<SDL_CameraID>(deviceId)));
    });

    // Close camera
    registerFunc(ctx, "_camera_close", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
        if (info && info->camera) {
            info->camera->close();
            info->currentFrame = nullptr;
            info->width = 0;
            info->height = 0;
        }
        return c.undefined();
    });

    // Destroy is now a no-op - GC handles cleanup via finalizer
    registerFunc(ctx, "_camera_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.undefined();
    });

    // Check if camera permission is approved
    registerFunc(ctx, "_camera_isApproved", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
        if (!info || !info->camera) {
            return c.boolean(false);
        }
        return c.boolean(info->camera->permissionState() == Camera::PermissionState::Approved);
    });

    // Get camera permission state
    registerFunc(ctx, "_camera_permissionState", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
        if (!info || !info->camera) {
            return c.string("denied");
        }
        switch (info->camera->permissionState()) {
            case Camera::PermissionState::Pending: return c.string("pending");
            case Camera::PermissionState::Approved: return c.string("approved");
            case Camera::PermissionState::Denied:
            default: return c.string("denied");
        }
    });

    // Get camera width
    registerFunc(ctx, "_camera_getWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
        if (info) {
            return c.number(info->width);
        }
        return c.number(0);
    });

    // Get camera height
    registerFunc(ctx, "_camera_getHeight", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
        if (info) {
            return c.number(info->height);
        }
        return c.number(0);
    });

    // Update camera frame - acquires frame and converts to SkImage
    // Returns true if we have valid frame data to draw (even if not new)
    registerFunc(ctx, "_camera_updateFrame", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
        if (!info || !info->camera) {
            return c.boolean(false);
        }

        // Check permission
        if (info->camera->permissionState() != Camera::PermissionState::Approved) {
            return c.boolean(false);
        }

        // Get device and queue from window
        if (!window) return c.boolean(false);
        WGPUDevice device = window->device();
        WGPUQueue queue = window->queue();
        if (!device || !queue) {
            return c.boolean(false);
        }

        // Try to update WebGPU texture from camera (may fail if no new frame)
        info->camera->updateTexture(device, queue);

        // Check if we have a valid texture (from this or previous frame)
        WGPUTexture tex = info->camera->texture();
        if (!tex) {
            return c.boolean(false);
        }

        // Always re-wrap the texture as SkImage each frame
        // (Graphite may invalidate the wrapper between frames)
        auto* recorder = window->graphiteRecorder();
        if (!recorder) {
            return c.boolean(false);
        }

        auto backendTex = skgpu::graphite::BackendTextures::MakeDawn(tex);
        if (!backendTex.isValid()) {
            return c.boolean(false);
        }

        info->currentFrame = SkImages::WrapTexture(
            recorder->recorder(),
            backendTex,
            kBGRA_8888_SkColorType,
            kPremul_SkAlphaType,
            SkColorSpace::MakeSRGB()
        );

        info->width = info->camera->width();
        info->height = info->camera->height();

        return c.boolean(info->currentFrame != nullptr);
    });

    // Draw camera frame - draws to current canvas
    registerFunc(ctx, "_camera_drawImage", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!currentCanvas) return c.undefined();

        auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
        if (!info || !info->currentFrame) {
            return c.undefined();
        }

        auto* img = info->currentFrame.get();
        auto numArgs = args.size();

        if (numArgs == 3) {
            // drawImage(camera, dx, dy)
            auto dx = getArg<float>(args, 1, 0.0f);
            auto dy = getArg<float>(args, 2, 0.0f);
            currentCanvas->drawImage(img, dx, dy);
        } else if (numArgs == 5) {
            // drawImage(camera, dx, dy, dWidth, dHeight)
            auto dx = getArg<float>(args, 1, 0.0f);
            auto dy = getArg<float>(args, 2, 0.0f);
            auto dw = getArg<float>(args, 3, 0.0f);
            auto dh = getArg<float>(args, 4, 0.0f);
            currentCanvas->drawImage(img, dx, dy, dw, dh);
        } else if (numArgs == 9) {
            // drawImage(camera, sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight)
            auto sx = getArg<float>(args, 1, 0.0f);
            auto sy = getArg<float>(args, 2, 0.0f);
            auto sw = getArg<float>(args, 3, 0.0f);
            auto sh = getArg<float>(args, 4, 0.0f);
            auto dx = getArg<float>(args, 5, 0.0f);
            auto dy = getArg<float>(args, 6, 0.0f);
            auto dw = getArg<float>(args, 7, 0.0f);
            auto dh = getArg<float>(args, 8, 0.0f);
            currentCanvas->drawImage(img, sx, sy, sw, sh, dx, dy, dw, dh);
        }

        return c.undefined();
    });

    // Get camera frame as shader for use with RuntimeShader
    // Returns a RawShader object for use as child shader
    registerFunc(ctx, "_camera_makeShader", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
        if (!info || !info->currentFrame) {
            return c.null();
        }

        // Create shader from the camera image (samples at pixel coordinates)
        auto imgShader = info->currentFrame->makeShader(
            SkTileMode::kClamp,
            SkTileMode::kClamp,
            SkSamplingOptions(SkFilterMode::kLinear)
        );

        if (!imgShader) {
            return c.null();
        }

        // Create RawShader object for use as child shader
        auto* rawInfo = new RawShaderInfo();
        rawInfo->shader = imgShader;
        return createRawShaderObject(c, rawInfo);
    });
}
#endif

void JsContext::Impl::registerFrameCaptureBindings()
{
    auto& ctx = *jsContext;
    // Create a FrameCapture object - returns JS object with private data
    registerFunc(ctx, "_framecapture_create", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto windowId = getArg<int>(args, 0, 0);
        (void)windowId;  // TODO: Support multi-window when context is available

        if (!window) return c.null();

        auto* info = new FrameCaptureInfo();
        if (context) {
            info->capture = std::make_unique<FrameCapture>(*context, window);
        } else {
            info->capture = std::make_unique<FrameCapture>(window);
        }
        return createFrameCaptureObject(c, info);
    });

    // Destroy a FrameCapture object - now a no-op, GC handles cleanup
    registerFunc(ctx, "_framecapture_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.undefined();
    });

    // Request a frame capture (async)
    registerFunc(ctx, "_framecapture_request", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
        if (!info || !info->capture) {
            return c.boolean(false);
        }

        // Parse optional region
        ScreenshotRegion region;
        if (args.size() > 1 && args[1].isObject()) {
            auto regionObj = args[1];
            if (regionObj.hasProperty("x")) {
                region.x = static_cast<int>(regionObj.getProperty("x").toNumber());
                region.y = static_cast<int>(regionObj.getProperty("y").toNumber());
                region.w = static_cast<int>(regionObj.getProperty("w").toNumber());
                region.h = static_cast<int>(regionObj.getProperty("h").toNumber());
                region.valid = region.w > 0 && region.h > 0;
            }
        }

        info->capture->requestCapture(region);
        return c.boolean(true);
    });

    // Check if capture is pending
    registerFunc(ctx, "_framecapture_isPending", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
        if (!info || !info->capture) {
            return c.boolean(false);
        }
        return c.boolean(info->capture->isPending());
    });

    // Check if captured data is ready
    registerFunc(ctx, "_framecapture_isReady", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
        if (!info || !info->capture) {
            return c.boolean(false);
        }
        return c.boolean(info->capture->isReady());
    });

    // Clear ready state (must call before next capture)
    registerFunc(ctx, "_framecapture_clearReady", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
        if (info && info->capture) {
            info->capture->clearReady();
        }
        return c.undefined();
    });

    // Get captured frame width
    registerFunc(ctx, "_framecapture_getWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
        if (info && info->capture) {
            return c.number(info->capture->getWidth());
        }
        return c.number(0);
    });

    // Get captured frame height
    registerFunc(ctx, "_framecapture_getHeight", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
        if (info && info->capture) {
            return c.number(info->capture->getHeight());
        }
        return c.number(0);
    });

    // Get bytes per row (for manual buffer processing)
    registerFunc(ctx, "_framecapture_getBytesPerRow", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
        if (info && info->capture) {
            return c.number(static_cast<int>(info->capture->getBytesPerRow()));
        }
        return c.number(0);
    });

    // Save captured frame to file
    registerFunc(ctx, "_framecapture_saveToFile", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
        auto path = getArgStr(args, 1, "");
        auto quality = getArg<int>(args, 2, 90);

        if (!info || !info->capture || path.empty()) {
            return c.boolean(false);
        }

        // Parse optional region
        ScreenshotRegion region;
        if (args.size() > 3 && args[3].isObject()) {
            auto regionObj = args[3];
            if (regionObj.hasProperty("x")) {
                region.x = static_cast<int>(regionObj.getProperty("x").toNumber());
                region.y = static_cast<int>(regionObj.getProperty("y").toNumber());
                region.w = static_cast<int>(regionObj.getProperty("w").toNumber());
                region.h = static_cast<int>(regionObj.getProperty("h").toNumber());
                region.valid = region.w > 0 && region.h > 0;
            }
        }

        info->capture->captureToFile(path, quality, region);
        return c.boolean(true);
    });

    // Get captured frame as base64 data URL (PNG or JPEG)
    // This returns null if not ready, or the data URL string if ready
    registerFunc(ctx, "_framecapture_getDataURL", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
        auto mimeType = getArgStr(args, 1, "image/png");
        auto quality = getArg<float>(args, 2, 0.92f);

        if (!info || !info->capture) {
            return c.undefined();  // null
        }
        if (!info->capture->isReady()) {
            return c.undefined();  // null - not ready yet
        }

        const void* data = info->capture->getBufferData();
        if (!data) {
            return c.undefined();  // null
        }

        int width = info->capture->getWidth();
        int height = info->capture->getHeight();
        uint32_t bytesPerRow = info->capture->getBytesPerRow();
        WGPUTextureFormat format = info->capture->getFormat();

        // Determine Skia color type
        SkColorType colorType;
        switch (format) {
            case WGPUTextureFormat_RGBA8Unorm:
            case WGPUTextureFormat_RGBA8UnormSrgb:
                colorType = kRGBA_8888_SkColorType;
                break;
            case WGPUTextureFormat_BGRA8Unorm:
            case WGPUTextureFormat_BGRA8UnormSrgb:
            default:
                colorType = kBGRA_8888_SkColorType;
                break;
        }

        // Create bitmap and copy data
        SkImageInfo imageInfo = SkImageInfo::Make(width, height, colorType, kPremul_SkAlphaType);
        SkBitmap bitmap;
        if (!bitmap.tryAllocPixels(imageInfo)) {
            return c.undefined();
        }

        // Copy row by row (source may have padding)
        const uint8_t* srcPixels = static_cast<const uint8_t*>(data);
        for (int y = 0; y < height; ++y) {
            memcpy(bitmap.getAddr(0, y), srcPixels + y * bytesPerRow, width * 4);
        }

        // Encode to PNG or JPEG
        SkDynamicMemoryWStream stream;
        bool success = false;

        if (mimeType == "image/jpeg" || mimeType == "image/jpg") {
            SkJpegEncoder::Options options;
            options.fQuality = static_cast<int>(quality * 100);
            success = SkJpegEncoder::Encode(&stream, bitmap.pixmap(), options);
        } else {
            // Default to PNG
            SkPngEncoder::Options options;
            success = SkPngEncoder::Encode(&stream, bitmap.pixmap(), options);
            mimeType = "image/png";
        }

        if (!success) {
            return c.undefined();
        }

        // Convert to base64
        sk_sp<SkData> encodedData = stream.detachAsData();
        const uint8_t* encodedBytes = static_cast<const uint8_t*>(encodedData->data());
        size_t encodedSize = encodedData->size();

        // Base64 encode
        static const char base64Chars[] =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

        std::string base64;
        base64.reserve(((encodedSize + 2) / 3) * 4);

        for (size_t i = 0; i < encodedSize; i += 3) {
            uint32_t n = (encodedBytes[i] << 16);
            if (i + 1 < encodedSize) n |= (encodedBytes[i + 1] << 8);
            if (i + 2 < encodedSize) n |= encodedBytes[i + 2];

            base64 += base64Chars[(n >> 18) & 0x3F];
            base64 += base64Chars[(n >> 12) & 0x3F];
            base64 += (i + 1 < encodedSize) ? base64Chars[(n >> 6) & 0x3F] : '=';
            base64 += (i + 2 < encodedSize) ? base64Chars[n & 0x3F] : '=';
        }

        // Return data URL
        std::string dataUrl = "data:" + mimeType + ";base64," + base64;
        return c.string(dataUrl);
    });
}


const char js_detail::imagesScript[] = R"JS(// Image class (HTMLImageElement-like)
class Image {
    constructor(width, height) {
        this._native = _image_create();
        this._onload = null;
        this._onerror = null;
        this._src = '';
        if (width !== undefined) this._width = width;
        if (height !== undefined) this._height = height;
    }

    get src() { return this._src; }
    set src(value) {
        this._src = String(value);
        this._generation = (this._generation || 0) + 1;
        if (/^https?:\/\//i.test(this._src)) {
            const generation = this._generation;
            this._source = null;
            _image_setSrc(this._native, null);
            fetch(this._src).then(response => response.ok ? response.arrayBuffer() : null)
                .then(data => { if (generation === this._generation) this._load(data); },
                      () => { if (generation === this._generation) this._load(null); });
            return;
        }
        let source;
        try { source = _assetImageSource(this._src); } catch { source = null; }
        this._load(source);
    }

    _pixels() { return loadImageData(this._source); }

    _load(source) {
        const value = this._src, generation = this._generation;
        this._source = source;
        _image_setSrc(this._native, source);
        const type = this.complete ? 'load' : 'error';
        const cb = this['on' + type];
        if (!cb && !this._listeners?.[type]?.size) return;
        setTimeout(() => {
            if (generation !== this._generation) return;
            const event = { type, target: this };
            cb?.call(this, type === 'load' ? event : Object.assign(new Error('Failed to load image: ' + value), event));
            this._listeners?.[type]?.forEach(fn => fn.call(this, event));
        }, 0);
    }

    addEventListener(type, fn) {
        this._listeners ??= Object.create(null);
        (this._listeners[type] ??= new Set()).add(fn);
    }

    removeEventListener(type, fn) {
        this._listeners?.[type]?.delete(fn);
    }

    get width() { return _image_getWidth(this._native); }
    set width(v) { this._width = v; }

    get height() { return _image_getHeight(this._native); }
    set height(v) { this._height = v; }

    get naturalWidth() { return _image_getNaturalWidth(this._native); }
    get naturalHeight() { return _image_getNaturalHeight(this._native); }

    get complete() { return _image_isComplete(this._native); }

    get onload() { return this._onload; }
    set onload(fn) { this._onload = fn; }

    get onerror() { return this._onerror; }
    set onerror(fn) { this._onerror = fn; }
}

)JS"
#ifdef MGFX_HAS_VIDEO
R"JS(
class VideoPlayer {
    constructor() {
        this.frame = Object.create(Image.prototype);
        this.frame._native = _video_create();
    }
    open(path, autoplay = true) { return _video(this.frame._native, 'open', path, autoplay); }
    update() { return _video(this.frame._native, 'update'); }
    play() { _video(this.frame._native, 'play'); }
    pause() { _video(this.frame._native, 'pause'); }
    seek(seconds) { return _video(this.frame._native, 'seek', seconds); }
    setLooping(enabled) { _video(this.frame._native, 'loop', enabled); }
    setVolume(volume) { _video(this.frame._native, 'volume', volume); }
    close() { _video(this.frame._native, 'close'); }
    get error() { return _video(this.frame._native, 'error'); }
    get paused() { return _video(this.frame._native, 'paused'); }
    get ended() { return _video(this.frame._native, 'ended'); }
    get position() { return _video(this.frame._native, 'position'); }
    get duration() { return _video(this.frame._native, 'duration'); }
}
)JS"
#endif
R"JS(// FrameCapture class - Capture window framebuffer
// Captures the rendered frame and provides access as data URL or saves to file
class FrameCapture {
    constructor(windowId = 0) {
        // Check if frame capture support is available
        if (typeof _framecapture_create !== 'function') {
            throw new Error('FrameCapture not available');
        }
        this._native = _framecapture_create(windowId);
        if (!this._native) {
            throw new Error('Failed to create FrameCapture');
        }
    }

    // Request a frame capture (async - must wait for isReady)
    // Optional region: {x, y, w, h} to capture a portion of the frame
    request(region = null) {
        if (!this._native) return false;
        return _framecapture_request(this._native, region);
    }

    // Check if a capture is pending (waiting for frame)
    get isPending() {
        if (!this._native) return false;
        return _framecapture_isPending(this._native);
    }

    // Check if captured data is ready to read
    get isReady() {
        if (!this._native) return false;
        return _framecapture_isReady(this._native);
    }

    // Get captured frame width
    get width() {
        if (!this._native) return 0;
        return _framecapture_getWidth(this._native);
    }

    // Get captured frame height
    get height() {
        if (!this._native) return 0;
        return _framecapture_getHeight(this._native);
    }

    // Get bytes per row (for raw buffer access)
    get bytesPerRow() {
        if (!this._native) return 0;
        return _framecapture_getBytesPerRow(this._native);
    }

    // Clear ready state (must call before next capture)
    clearReady() {
        if (!this._native) return;
        _framecapture_clearReady(this._native);
    }

    // Save captured frame to file (PNG or JPEG based on extension)
    // quality: 1-100 for JPEG (ignored for PNG)
    // region: optional {x, y, w, h} to save a portion
    saveToFile(path, quality = 90, region = null) {
        if (!this._native) return false;
        return _framecapture_saveToFile(this._native, path, quality, region);
    }

    // Get captured frame as base64 data URL
    // mimeType: 'image/png' or 'image/jpeg'
    // quality: 0.0-1.0 for JPEG (ignored for PNG)
    // Returns null if not ready, data URL string if ready
    getDataURL(mimeType = 'image/png', quality = 0.92) {
        if (!this._native) return null;
        return _framecapture_getDataURL(this._native, mimeType, quality);
    }

    // Promise-based capture - request and wait for completion
    // Returns: {width, height, dataURL}
    async captureFrame(options = {}) {
        const mimeType = options.mimeType || 'image/png';
        const quality = options.quality || 0.92;
        const region = options.region || null;

        // Request capture
        this.request(region);

        // Wait for capture to complete (poll each frame)
        return new Promise((resolve, reject) => {
            const check = () => {
                if (this.isReady) {
                    const dataURL = this.getDataURL(mimeType, quality);
                    const width = this.width;
                    const height = this.height;
                    this.clearReady();
                    if (dataURL) {
                        resolve({ width, height, dataURL });
                    } else {
                        reject(new Error('Failed to encode frame'));
                    }
                } else if (this.isPending) {
                    requestAnimationFrame(check);
                } else {
                    reject(new Error('Capture failed'));
                }
            };
            requestAnimationFrame(check);
        });
    }

    // Promise-based save to file
    async saveToFileAsync(path, quality = 90, region = null) {
        // Request capture
        this.request(region);

        // Wait for capture to complete
        return new Promise((resolve, reject) => {
            const check = () => {
                if (this.isReady) {
                    const success = this.saveToFile(path, quality, region);
                    this.clearReady();
                    if (success) {
                        resolve(path);
                    } else {
                        reject(new Error('Failed to save frame'));
                    }
                } else if (this.isPending) {
                    requestAnimationFrame(check);
                } else {
                    reject(new Error('Capture failed'));
                }
            };
            requestAnimationFrame(check);
        });
    }

    // Destroy the FrameCapture (no-op, GC handles cleanup)
    destroy() {
    }
}

)JS" R"JS(// CameraCapture class - Access device cameras
// NOTE: Requires MGFX_HAS_CAMERA=ON and app bundle with camera permissions on macOS
class CameraCapture {
    constructor() {
        // Check if camera support is available
        if (typeof _camera_create !== 'function') {
            throw new Error('Camera support not available. Ensure MGFX_HAS_CAMERA=ON');
        }
        this._native = _camera_create();
    }

    // Enumerate available cameras - returns array of {id, name}
    static enumerate() {
        if (typeof _camera_enumerate !== 'function') {
            return [];
        }
        return _camera_enumerate();
    }

    // Open camera by device ID (0 = default camera)
    open(deviceId = 0) {
        if (!this._native) return false;
        return _camera_open(this._native, deviceId);
    }

    // Close the camera
    close() {
        if (!this._native) return;
        _camera_close(this._native);
    }

    // Destroy - now a no-op, GC handles cleanup
    destroy() {
        this._native = null;
    }

    // Check if camera permission is approved
    get isApproved() {
        if (!this._native) return false;
        return _camera_isApproved(this._native);
    }

    // Get permission state: 'pending', 'approved', or 'denied'
    get permissionState() {
        if (!this._native) return 'denied';
        return _camera_permissionState(this._native);
    }

    // Get current frame width (0 if no frame yet)
    get width() {
        if (!this._native) return 0;
        return _camera_getWidth(this._native);
    }

    // Get current frame height (0 if no frame yet)
    get height() {
        if (!this._native) return 0;
        return _camera_getHeight(this._native);
    }

    // Update frame from camera - returns true if new frame available
    // Must be called each frame before drawing
    updateFrame() {
        if (!this._native) return false;
        return _camera_updateFrame(this._native);
    }

    // Draw camera frame to canvas
    // Supports same signatures as drawImage:
    //   draw(dx, dy)
    //   draw(dx, dy, dWidth, dHeight)
    //   draw(sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight)
    draw(dx, dy, dw, dh, sx, sy, sw, sh) {
        if (!this._native) return;
        if (arguments.length === 2) {
            _camera_drawImage(this._native, dx, dy);
        } else if (arguments.length === 4) {
            _camera_drawImage(this._native, dx, dy, dw, dh);
        } else if (arguments.length === 8) {
            _camera_drawImage(this._native, dx, dy, dw, dh, sx, sy, sw, sh);
        }
    }

    // Get camera frame as shader for use with RuntimeShader
    // Returns shader ID or -1 on failure
    makeShader() {
        if (!this._native) return -1;
        return _camera_makeShader(this._native);
    }
}

)JS";

const char js_detail::svgScript[] = R"JS(// SVGImage class - similar to HTML Image but for SVG
class SVGImage {
    constructor() {
        this._native = null;
        this._loaded = false;
        this._onload = null;
        this._onerror = null;
    }

    /**
     * Load SVG from a file path (relative to script base path)
     * @param {string} path - Path to SVG file
     */
    static async load(path) {
        const img = new SVGImage();
        return new Promise((resolve, reject) => {
            const native = _svg_loadFromFile(path);
            if (!native) {
                reject(new Error(`Failed to load SVG: ${path}`));
            } else {
                img._native = native;
                img._loaded = true;
                resolve(img);
            }
        });
    }

    /**
     * Create SVG from string content
     * @param {string} svgContent - SVG markup string
     */
    static fromString(svgContent) {
        const img = new SVGImage();
        const native = _svg_loadFromString(svgContent);
        if (!native) {
            throw new Error('Failed to parse SVG content');
        }
        img._native = native;
        img._loaded = true;
        return img;
    }

    /**
     * Get intrinsic width of SVG
     */
    get width() {
        return this._native ? _svg_getWidth(this._native) : 0;
    }

    /**
     * Get intrinsic height of SVG
     */
    get height() {
        return this._native ? _svg_getHeight(this._native) : 0;
    }

    /**
     * Check if the SVG is loaded and valid
     */
    get loaded() {
        return this._loaded && this._native;
    }

    /**
     * Set container size for responsive SVGs (percentage dimensions)
     * @param {number} width - Container width
     * @param {number} height - Container height
     */
    setContainerSize(width, height) {
        if (this._native) {
            _svg_setContainerSize(this._native, width, height);
        }
    }

    /**
     * Clean up resources - now a no-op, GC handles cleanup
     */
    dispose() {
        this._native = null;
        this._loaded = false;
    }
}
)JS";

const char js_detail::fontsScript[] = R"JS(// FontManager - enumerate system fonts
const FontManager = {
    /**
     * Get all font family names available on the system
     * @returns {string[]} Array of font family names sorted alphabetically
     */
    enumerateFamilies() {
        return _font_enumerateFamilies();
    },

    /**
     * Get available styles for a specific font family
     * @param {string} family - The font family name
     * @returns {Array<{name: string, weight: number, width: number, italic: boolean}>} Array of style info
     */
    getStyles(family) {
        return _font_getStyles(family);
    }
};

)JS";

void JsContext::setResourceManager(ResourceManager* resources)
{
    impl_->resourceManager = resources;
}

ResourceManager* JsContext::resourceManager() const
{
    return impl_->resourceManager;
}

} // namespace mgfx

#endif // MGFX_HAS_JS
