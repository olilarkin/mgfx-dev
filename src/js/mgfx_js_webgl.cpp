// WebGL subset backed by ANGLE: Skia's prebuilt DLLs on Windows, built from source
// on macOS and Linux (cmake/WebGL.cmake).
#include "mgfx_canvas.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkImage.h"
#include <jsengine/jsengine.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#define GL_GLEXT_PROTOTYPES 1
#include <GLES2/gl2ext.h>
#include <algorithm>
#include <climits>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

namespace mgfx {
namespace {
using namespace jsengine;
using Args = std::span<const Value>;

// An embedding application may already use EGL on this thread. Give its context
// back, but leave ours current when there was none: on ANGLE's OpenGL backend
// (Linux), releasing and rebinding the context between calls loses draws on
// some drivers (Mesa Iris).
struct RestoreEGL {
    EGLContext context = eglGetCurrentContext();
    EGLDisplay display = context ? eglGetCurrentDisplay() : EGL_NO_DISPLAY;
    EGLSurface draw = context ? eglGetCurrentSurface(EGL_DRAW) : EGL_NO_SURFACE;
    EGLSurface read = context ? eglGetCurrentSurface(EGL_READ) : EGL_NO_SURFACE;

    ~RestoreEGL() {
        if (context && context != eglGetCurrentContext())
            eglMakeCurrent(display, draw, read, context);
    }
};

// Each JS runtime owns a drawing buffer. Resizing replaces just the pbuffer,
// preserving shader programs, textures, VAOs and other context state.
struct DrawingBuffer {
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLConfig config = nullptr;
    EGLContext context = EGL_NO_CONTEXT;
    EGLSurface surface = EGL_NO_SURFACE;
    int width = 0, height = 0;
    bool legacy = false;

    ~DrawingBuffer() {
        if (!context) return;
        if (eglGetCurrentContext() == context)
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (surface) eglDestroySurface(display, surface);
        eglDestroyContext(display, context);
        // The default EGL display may be shared with other runtimes.
    }

    bool resize(int w, int h, int version) {
        if (w < 1 || h < 1 || int64_t(w) * h > 16777216) return false;
        if (!context) {
#ifdef __linux__
            // Without a window system, ANGLE runs on the driver's surfaceless EGL platform.
            const EGLAttrib platform[] = { EGL_PLATFORM_ANGLE_NATIVE_PLATFORM_TYPE_ANGLE,
                EGL_PLATFORM_SURFACELESS_MESA, EGL_NONE };
            display = eglGetPlatformDisplay(EGL_PLATFORM_ANGLE_ANGLE, EGL_DEFAULT_DISPLAY, platform);
#else
            display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
#endif
            if (!eglInitialize(display, nullptr, nullptr)) return false;
            const EGLint attrs[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE,
                EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
                EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8, EGL_NONE };
            EGLint count = 0;
            if (!eglChooseConfig(display, attrs, &config, 1, &count) || !count) return false;
            const EGLint options[] = { EGL_CONTEXT_CLIENT_VERSION, version == 1 ? 2 : 3,
                EGL_CONTEXT_WEBGL_COMPATIBILITY_ANGLE, EGL_TRUE,
                EGL_CONTEXT_CLIENT_ARRAYS_ENABLED_ANGLE, EGL_FALSE,
                EGL_ROBUST_RESOURCE_INITIALIZATION_ANGLE, EGL_TRUE, EGL_NONE };
            context = eglCreateContext(display, config, EGL_NO_CONTEXT, options);
            if (!context) return false;
            legacy = version == 1;
        }
        if (surface && w == width && h == height) return true;
        const EGLint size[] = { EGL_WIDTH, w, EGL_HEIGHT, h, EGL_NONE };
        auto next = eglCreatePbufferSurface(display, config, size);
        if (!next) return false;
        if (!eglMakeCurrent(display, next, next, context)) {
            eglDestroySurface(display, next);
            return false;
        }
        if (surface) eglDestroySurface(display, surface);
        surface = next;
        width = w;
        height = h;
        return true;
    }

    void present(Canvas2D& target, float w, float h) {
        GLint previous = 0;
        const GLenum binding = legacy ? GL_FRAMEBUFFER_BINDING : GL_READ_FRAMEBUFFER_BINDING;
        const GLenum framebuffer = legacy ? GL_FRAMEBUFFER : GL_READ_FRAMEBUFFER;
        glGetIntegerv(binding, &previous);
        glBindFramebuffer(framebuffer, 0);
        GLint read = 0;
        if (!legacy) {
            glGetIntegerv(GL_READ_BUFFER, &read);
            glReadBuffer(GL_BACK);
        }
        std::vector<uint32_t> pixels(size_t(width) * height);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        if (!legacy) glReadBuffer(read);
        glBindFramebuffer(framebuffer, previous);
        for (int y = 0; y < height / 2; ++y) {
            auto row = pixels.begin() + size_t(width) * y;
            std::swap_ranges(row, row + width, pixels.end() - size_t(width) * (y + 1));
        }
        SkPixmap map(SkImageInfo::Make(width, height, kRGBA_8888_SkColorType, kPremul_SkAlphaType),
                     pixels.data(), size_t(width) * 4);
        auto image = SkImages::RasterFromPixmapCopy(map);
        if (image) target.drawImage(image.get(), 0, 0, w, h);
    }
};

template<typename T>
T scalar(const Value& v) {
    if constexpr (std::is_floating_point_v<T>) return static_cast<T>(v.toNumber());
    else return static_cast<T>(v.toInt32());
}

template<typename R, typename... T, size_t... I>
Value invoke(jsengine::Context& c, Args a, R (GL_APIENTRY *fn)(T...), std::index_sequence<I...>) {
    if (a.size() >= sizeof...(T)) {
        if constexpr (std::is_void_v<R>) fn(scalar<T>(a[I])...);
        else return c.number(fn(scalar<T>(a[I])...));
    }
    return c.undefined();
}

template<typename R, typename... T>
Value invoke(jsengine::Context& c, Args a, R (GL_APIENTRY *fn)(T...)) {
    return invoke(c, a, fn, std::index_sequence_for<T...>{});
}

Value dispatch(jsengine::Context& c, DrawingBuffer& buffer, Canvas2D* target, Args args) {
    if (args.empty()) return c.undefined();
    const auto op = args.front().toString();
    const auto a = args.subspan(1);
    // Avoid invoking JS coercion hooks while holding a pointer into an ArrayBuffer.
    auto i = [&](size_t n) -> GLint {
        return n < a.size() && (a[n].isNumber() || a[n].isBoolean()) ? a[n].toInt32() : 0;
    };
    if (op == "resize") return c.boolean(buffer.resize(i(0), i(1), i(2)));
    if (!buffer.surface || (eglGetCurrentContext() != buffer.context &&
        !eglMakeCurrent(buffer.display, buffer.surface, buffer.surface, buffer.context))) return c.null();
    if (op == "present" && target) {
        buffer.present(*target, float(i(0)), float(i(1)));
        return c.undefined();
    }
    // Never let an integer from JS become a client memory pointer.
    if (op == "BindBuffer" && i(0) != GL_ARRAY_BUFFER && i(0) != GL_ELEMENT_ARRAY_BUFFER)
        return c.undefined();
#define CALL(name) if (op == #name) return invoke(c, a, gl##name);
    CALL(ActiveTexture)
    CALL(AttachShader)
    CALL(BindBuffer)
    CALL(BindFramebuffer)
    CALL(BindRenderbuffer)
    CALL(BindTexture)
    CALL(BindVertexArray)
    CALL(BlendColor)
    CALL(BlendEquation)
    CALL(BlendEquationSeparate)
    CALL(BlendFunc)
    CALL(BlendFuncSeparate)
    CALL(CheckFramebufferStatus)
    CALL(Clear)
    CALL(ClearColor)
    CALL(ClearDepthf)
    CALL(ClearStencil)
    CALL(ColorMask)
    CALL(CompileShader)
    CALL(CreateProgram)
    CALL(CreateShader)
    CALL(CullFace)
    CALL(DeleteProgram)
    CALL(DeleteShader)
    CALL(DepthFunc)
    CALL(DepthMask)
    CALL(DepthRangef)
    CALL(DetachShader)
    CALL(Disable)
    CALL(DisableVertexAttribArray)
    CALL(Enable)
    CALL(EnableVertexAttribArray)
    CALL(Finish)
    CALL(Flush)
    CALL(FramebufferRenderbuffer)
    CALL(FramebufferTexture2D)
    CALL(FramebufferTextureLayer)
    CALL(FrontFace)
    CALL(GenerateMipmap)
    CALL(GetError)
    CALL(Hint)
    CALL(IsEnabled)
    CALL(LineWidth)
    CALL(LinkProgram)
    CALL(PolygonOffset)
    CALL(RenderbufferStorage)
    CALL(RenderbufferStorageMultisample)
    CALL(SampleCoverage)
    CALL(Scissor)
    CALL(StencilFunc)
    CALL(StencilFuncSeparate)
    CALL(StencilMask)
    CALL(StencilMaskSeparate)
    CALL(StencilOp)
    CALL(StencilOpSeparate)
    CALL(TexParameterf)
    CALL(TexParameteri)
    CALL(TexStorage2D)
    CALL(TexStorage3D)
    CALL(UseProgram)
    CALL(ValidateProgram)
    CALL(VertexAttribDivisor)
    CALL(Viewport)
    CALL(DrawArrays)
    CALL(DrawArraysInstanced)
    CALL(ReadBuffer)
    CALL(BlitFramebuffer)
    CALL(CopyTexSubImage2D)
    CALL(Uniform1i)
    CALL(Uniform2i)
    CALL(Uniform3i)
    CALL(Uniform4i)
    CALL(Uniform1f)
    CALL(Uniform2f)
    CALL(Uniform3f)
    CALL(Uniform4f)
    CALL(Uniform1ui)
    CALL(VertexAttrib1f)
    CALL(VertexAttrib2f)
    CALL(VertexAttrib3f)
    CALL(VertexAttrib4f)
#undef CALL
#define RESOURCE(name) \
    if (op == "Create" #name) { GLuint id = 0; glGen##name##s(1, &id); return c.number(id); } \
    if (op == "Delete" #name) { GLuint id = i(0); glDelete##name##s(1, &id); return c.undefined(); }
    RESOURCE(Buffer)
    RESOURCE(Texture)
    RESOURCE(Framebuffer)
    RESOURCE(Renderbuffer)
    RESOURCE(VertexArray)
#undef RESOURCE
    if (!a.empty() && op == "RequestExtension") {
        // ANGLE keeps extensions off in a WebGL context until they are asked for.
        const auto name = "GL_" + a[0].toString();
        auto listed = [&](GLenum key) {
            const auto* list = reinterpret_cast<const char*>(glGetString(key));
            return list && (" " + std::string(list) + " ").find(" " + name + " ") != std::string::npos;
        };
        if (!listed(GL_EXTENSIONS) && listed(GL_REQUESTABLE_EXTENSIONS_ANGLE))
            glRequestExtensionANGLE(name.c_str());
        return c.boolean(listed(GL_EXTENSIONS));
    }
    if (op == "GetParameter") {
        GLint values[4]{};
        GLsizei length = 0;
        glGetIntegervRobustANGLE(i(0), 4, &length, values);
        if (length <= 1) return c.number(values[0]);
        return c.newArrayBuffer(values, sizeof(values));
    }
    if (op == "GetShaderPrecisionFormat") {
        GLint range[2]{}, precision = 0;
        glGetShaderPrecisionFormat(i(0), i(1), range, &precision);
        auto info = c.object();
        info.setProperty("rangeMin", c.number(range[0]));
        info.setProperty("rangeMax", c.number(range[1]));
        info.setProperty("precision", c.number(precision));
        return info;
    }
    if (op == "GetShaderParameter" || op == "GetProgramParameter") {
        GLint result = 0;
        if (op == "GetShaderParameter") glGetShaderivRobustANGLE(i(0), i(1), 1, nullptr, &result);
        else glGetProgramivRobustANGLE(i(0), i(1), 1, nullptr, &result);
        return c.number(result);
    }
    if (op == "GetShaderInfoLog" || op == "GetProgramInfoLog") {
        char log[4096]{};
        if (op == "GetShaderInfoLog") glGetShaderInfoLog(i(0), sizeof(log), nullptr, log);
        else glGetProgramInfoLog(i(0), sizeof(log), nullptr, log);
        return c.string(log);
    }
    if (op == "GetActiveUniform" || op == "GetActiveAttrib") {
        char name[1024]{};
        GLint size = 0;
        GLenum type = 0;
        if (op == "GetActiveUniform") glGetActiveUniform(i(0), i(1), sizeof(name), nullptr, &size, &type, name);
        else glGetActiveAttrib(i(0), i(1), sizeof(name), nullptr, &size, &type, name);
        if (!size) return c.null();
        auto info = c.object();
        info.setProperty("name", c.string(name));
        info.setProperty("size", c.number(size));
        info.setProperty("type", c.number(type));
        return info;
    }
    if (a.size() >= 2 && op == "GetUniformLocation") return c.number(glGetUniformLocation(i(0), a[1].toString().c_str()));
    if (a.size() >= 2 && op == "GetAttribLocation") return c.number(glGetAttribLocation(i(0), a[1].toString().c_str()));
    if (a.size() >= 3 && op == "BindAttribLocation") glBindAttribLocation(i(0), i(1), a[2].toString().c_str());
    if (a.size() >= 2 && op == "ShaderSource") {
        auto source = a[1].toString();
        auto ptr = source.c_str();
        glShaderSource(i(0), 1, &ptr, nullptr);
    }
    if (op == "VertexAttribPointer" || op == "VertexAttribIPointer") {
        GLint bound = 0;
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &bound);
        if (!bound) return c.undefined();
        if (op == "VertexAttribPointer")
            glVertexAttribPointer(i(0), i(1), i(2), GLboolean(i(3)), i(4), reinterpret_cast<void*>(uintptr_t(i(5))));
        else glVertexAttribIPointer(i(0), i(1), i(2), i(3), reinterpret_cast<void*>(uintptr_t(i(4))));
    }
    if (op == "DrawElements" || op == "DrawElementsInstanced") {
        GLint bound = 0;
        glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &bound);
        if (!bound) return c.undefined();
        auto offset = reinterpret_cast<void*>(uintptr_t(i(3)));
        if (op == "DrawElements") glDrawElements(i(0), i(1), i(2), offset);
        else glDrawElementsInstanced(i(0), i(1), i(2), offset, i(4));
    }
    if (op == "PixelStorei" && i(0) == GL_UNPACK_ALIGNMENT) glPixelStorei(i(0), i(1));
    size_t bytes = 0;
    void* data = !a.empty() && a.back().isArrayBuffer() ? a.back().getArrayBufferData(&bytes) : nullptr;
    if (bytes > INT_MAX) return c.undefined();
    const auto n = GLsizei(bytes);
    if (op == "BufferData") glBufferData(i(0), data ? n : i(2), data, i(1));
    if (op == "BufferSubData" && data) glBufferSubData(i(0), i(1), n, data);
    if (op == "DrawBuffers" && data) glDrawBuffers(n / 4, static_cast<GLenum*>(data));
    if (op == "TexImage2D") glTexImage2DRobustANGLE(i(0),i(1),i(2),i(3),i(4),i(5),i(6),i(7),n,data);
    if (op == "TexSubImage2D" && data) glTexSubImage2DRobustANGLE(i(0),i(1),i(2),i(3),i(4),i(5),i(6),i(7),n,data);
    if (op == "TexImage3D") glTexImage3DRobustANGLE(i(0),i(1),i(2),i(3),i(4),i(5),i(6),i(7),i(8),n,data);
    if (op == "TexSubImage3D" && data) glTexSubImage3DRobustANGLE(i(0),i(1),i(2),i(3),i(4),i(5),i(6),i(7),i(8),i(9),n,data);
    if (op == "ReadPixels" && data) glReadPixelsRobustANGLE(i(0),i(1),i(2),i(3),i(4),i(5),n,nullptr,nullptr,nullptr,data);
    if (!data) return c.undefined();
#define VECTOR(dim) \
    if (op == "Uniform" #dim "fv") glUniform##dim##fv(i(0), n / (4 * dim), static_cast<float*>(data)); \
    if (op == "Uniform" #dim "iv") glUniform##dim##iv(i(0), n / (4 * dim), static_cast<GLint*>(data)); \
    if (op == "VertexAttrib" #dim "fv" && n >= 4 * dim) glVertexAttrib##dim##fv(i(0), static_cast<float*>(data));
    VECTOR(1)
    VECTOR(2)
    VECTOR(3)
    VECTOR(4)
#undef VECTOR
    if (op == "UniformMatrix2fv") glUniformMatrix2fv(i(0), n / 16, GL_FALSE, static_cast<float*>(data));
    if (op == "UniformMatrix3fv") glUniformMatrix3fv(i(0), n / 36, GL_FALSE, static_cast<float*>(data));
    if (op == "UniformMatrix4fv") glUniformMatrix4fv(i(0), n / 64, GL_FALSE, static_cast<float*>(data));
    return c.undefined();
}
} // namespace

void registerWebGLBindings(jsengine::Context& ctx, Canvas2D** canvas, bool& present) {
    ctx.setGlobal("_gl", ctx.function("_gl", [buffer = std::make_shared<DrawingBuffer>(), canvas, &present]
        (jsengine::Context& c, jsengine::Value, Args args) {
            if (args.size() == 1 && args[0].toString() == "autoPresent") {
                present = true;
                return c.undefined();
            }
            RestoreEGL restore;
            return dispatch(c, *buffer, *canvas, args);
        }));
    ctx.eval(
#include "mgfx_js_webgl.inc"
    , "webgl.js");
}
} // namespace mgfx
