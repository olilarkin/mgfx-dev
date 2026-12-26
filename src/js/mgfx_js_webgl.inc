R"JS(
(() => {
    const enums = {
)JS"
#include "mgfx_gl_enums.inc"
R"JS(
        NONE: 0, ZERO: 0, ONE: 1, FALSE: 0, TRUE: 1, NO_ERROR: 0,
        UNPACK_FLIP_Y_WEBGL: 0x9240, UNPACK_PREMULTIPLY_ALPHA_WEBGL: 0x9241,
        UNPACK_COLORSPACE_CONVERSION_WEBGL: 0x9243, BROWSER_DEFAULT_WEBGL: 0x9244
    };
    const dispatch = _gl;
    delete globalThis._gl;
    const contextKey = Symbol("WebGL context");
    const buffers = new WeakMap();
    const ids = new WeakMap();
    function handle(gl, id, missing = 0) {
        if (id == null || id === missing) return null;
        const obj = {};
        ids.set(obj, {gl, id});
        return obj;
    }
    function native(gl, op, ...args) {
        const buffer = buffers.get(gl);
        if (!buffer) throw TypeError('Invalid WebGL context');
        // ANGLE object names and uniform locations are local to a context.
        for (let i = 0; i < args.length; ++i) {
            if (typeof args[i] !== 'object') continue;
            const entry = ids.get(args[i]);
            if (!entry) continue;
            if (entry.gl !== gl) {
                buffer.error = enums.INVALID_OPERATION;
                return null;
            }
            args[i] = entry.id;
        }
        if (op === 'GetError' && buffer.error) {
            const error = buffer.error;
            buffer.error = 0;
            return error;
        }
        return dispatch(buffer, op, ...args);
    }
    function bytes(view, start = 0, length = 0) {
        if (view == null || view instanceof ArrayBuffer) return view;
        if (!ArrayBuffer.isView(view)) throw TypeError('Expected an ArrayBufferView');
        const stride = view.BYTES_PER_ELEMENT || 1;
        const offset = view.byteOffset + start * stride;
        const end = length ? offset + length * stride : view.byteOffset + view.byteLength;
        if (offset < view.byteOffset || end > view.byteOffset + view.byteLength || end < offset)
            throw RangeError('Invalid data range');
        return !offset && end === view.buffer.byteLength ? view.buffer : view.buffer.slice(offset, end);
    }
    // Extensions that only add formats or enums. A version limits one to that WebGL version.
    const extensions = {
        EXT_color_buffer_float: {version:2},
        EXT_color_buffer_half_float: {RGBA16F_EXT:0x881A, RGB16F_EXT:0x881B,
            FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE_EXT:0x8211, UNSIGNED_NORMALIZED_EXT:0x8C17},
        OES_texture_float_linear: {},
        EXT_texture_filter_anisotropic: {TEXTURE_MAX_ANISOTROPY_EXT:0x84FE, MAX_TEXTURE_MAX_ANISOTROPY_EXT:0x84FF}
    };
    class GLContext {
        get drawingBufferWidth() { this._resize(); return this.canvas.width; }
        get drawingBufferHeight() { this._resize(); return this.canvas.height; }
        _resize() {
            const {width, height} = this.canvas;
            if (width === this._w && height === this._h) return;
            if (!native(this, 'resize', Math.max(1,width), Math.max(1,height),this._version,this._attrs.antialias))
                throw Error('Could not allocate WebGL drawing buffer');
            this._w = width;
            this._h = height;
        }
        _present(...rect) { this._resize(); native(this, 'present', ...rect); }
        _pixels() {
            this._resize();
            const data = new Uint8ClampedArray(native(this, 'snapshot'));
            return {data, width:this._w, height:this._h};
        }
        getContextAttributes() { return {...this._attrs}; }
        isContextLost() { return false; }
        getSupportedExtensions() { return Object.keys(extensions).filter(name => this.getExtension(name)); }
        getExtension(name) {
            if (!Object.hasOwn(extensions,name)) return null;
            const {version, ...constants} = extensions[name];
            if (version && version !== this._version) return null;
            return this._extensions[name] ??= native(this, 'RequestExtension',name) ? constants : null;
        }
        getShaderPrecisionFormat(type, format) {
            return native(this, 'GetShaderPrecisionFormat',type,format);
        }
        getParameter(key) {
            switch (key) {
                case this.VERSION: return 'WebGL ' + this._version + '.0 (MGFX ANGLE)';
                case this.SHADING_LANGUAGE_VERSION: return this._version === 1 ? 'WebGL GLSL ES 1.00' : 'WebGL GLSL ES 3.00';
                case this.VENDOR: return 'MGFX';
                case this.RENDERER: return 'ANGLE';
                case this.UNPACK_FLIP_Y_WEBGL: return this._flip;
                case this.UNPACK_PREMULTIPLY_ALPHA_WEBGL: return this._premultiply;
            }
            const result = native(this, 'GetParameter', key);
            if (!(result instanceof ArrayBuffer)) return result;
            const array = new Int32Array(result);
            if (key === this.MAX_VIEWPORT_DIMS) return array.slice(0,2);
            if (key === this.ALIASED_LINE_WIDTH_RANGE || key === this.ALIASED_POINT_SIZE_RANGE)
                return new Float32Array(array.slice(0,2));
            return array;
        }
        getProgramParameter(program, key) {
            const n = native(this, 'GetProgramParameter',program,key);
            return [this.LINK_STATUS,this.VALIDATE_STATUS,this.DELETE_STATUS].includes(key) ? !!n : n;
        }
        getShaderParameter(shader, key) {
            const n = native(this, 'GetShaderParameter',shader,key);
            return key === this.SHADER_TYPE ? n : !!n;
        }
        getUniformLocation(program, name) {
            return handle(this, native(this, 'GetUniformLocation',program,name), -1);
        }
        pixelStorei(key, v) {
            if (key === this.UNPACK_FLIP_Y_WEBGL) this._flip = !!v;
            else if (key === this.UNPACK_PREMULTIPLY_ALPHA_WEBGL) this._premultiply = !!v;
            else native(this, 'PixelStorei',key,v);
        }
        bufferData(target, src, usage, offset, length) {
            if (typeof src === 'number') native(this, 'BufferData',target,usage,src,null);
            else native(this, 'BufferData',target,usage,0,bytes(src,offset,length));
        }
        bufferSubData(target, dst, src, offset, length) {
            native(this, 'BufferSubData',target,dst,bytes(src,offset,length));
        }
        drawBuffers(list) { native(this, 'DrawBuffers',new Uint32Array(list).buffer); }
        readPixels(x,y,w,h,format,type,dst,offset=0) {
            const data = bytes(dst,offset);
            native(this, 'ReadPixels',x,y,w,h,format,type,data);
            if (data !== dst.buffer) new Uint8Array(dst.buffer,dst.byteOffset+offset*dst.BYTES_PER_ELEMENT).set(new Uint8Array(data));
        }
    }
    const proto = GLContext.prototype;
    Object.assign(proto,enums);
    Object.assign(GLContext,enums);
    function method(name) {
        if (name === 'ClearDepthf') return 'clearDepth';
        if (name === 'DepthRangef') return 'depthRange';
        return name[0].toLowerCase() + name.slice(1);
    }
    for (const op of `
        ActiveTexture AttachShader BindBuffer BindFramebuffer BindRenderbuffer BindTexture
        BindVertexArray BlendColor BlendEquation BlendEquationSeparate BlendFunc BlendFuncSeparate
        CheckFramebufferStatus Clear ClearColor ClearDepthf ClearStencil ColorMask CompileShader
        CreateProgram CreateShader CullFace DeleteProgram DeleteShader DepthFunc DepthMask
        DepthRangef DetachShader Disable DisableVertexAttribArray Enable EnableVertexAttribArray
        Finish Flush FramebufferRenderbuffer FramebufferTexture2D FramebufferTextureLayer
        FrontFace GenerateMipmap GetError Hint IsEnabled LineWidth LinkProgram PolygonOffset
        RenderbufferStorage RenderbufferStorageMultisample SampleCoverage Scissor StencilFunc
        StencilFuncSeparate StencilMask StencilMaskSeparate StencilOp StencilOpSeparate
        TexParameterf TexParameteri TexStorage2D TexStorage3D UseProgram ValidateProgram
        VertexAttribDivisor Viewport DrawArrays DrawArraysInstanced ReadBuffer BlitFramebuffer
        CopyTexSubImage2D Uniform1i Uniform2i Uniform3i Uniform4i Uniform1f Uniform2f Uniform3f
        Uniform4f Uniform1ui VertexAttrib1f VertexAttrib2f VertexAttrib3f VertexAttrib4f
        CreateBuffer DeleteBuffer CreateTexture DeleteTexture CreateFramebuffer DeleteFramebuffer
        CreateRenderbuffer DeleteRenderbuffer CreateVertexArray DeleteVertexArray GetShaderInfoLog
        GetProgramInfoLog GetActiveUniform GetActiveAttrib GetAttribLocation BindAttribLocation
        ShaderSource VertexAttribPointer VertexAttribIPointer DrawElements
        DrawElementsInstanced
    `.trim().split(/\s+/)) {
        proto[method(op)] = function(...args) {
            if (op.startsWith('Uniform') && args[0] == null) return;
            if (op === 'Clear' || op.startsWith('Draw') || op === 'Viewport') this._resize();
            const r = native(this, op,...args);
            return op.startsWith('Create') ? handle(this, r) : r;
        };
    }
    for (let dim = 1; dim <= 4; ++dim) {
        for (const op of ['Uniform'+dim+'fv','Uniform'+dim+'iv','VertexAttrib'+dim+'fv','UniformMatrix'+dim+'fv']) {
            if (op === 'UniformMatrix1fv') continue;
            const Type = op.endsWith('iv') ? Int32Array : Float32Array;
            proto[method(op)] = function(location,...args) {
                if (location == null) return;
                if (op.startsWith('UniformMatrix') && args.shift()) throw Error('Matrix transpose must be false');
                const [src,start,length] = args;
                native(this, op,location,bytes(src instanceof Type ? src : new Type(src),start,length));
            };
        }
    }
    for (const op of ['TexImage2D','TexSubImage2D','TexImage3D','TexSubImage3D']) {
        proto[method(op)] = function(...args) {
            const index = op.endsWith('2D') ? 8 : op === 'TexImage3D' ? 9 : 10;
            // Browser image overloads omit dimensions and the border argument.
            if ((op === 'TexImage2D' && args.length === 6) ||
                (op === 'TexSubImage2D' && args.length === 7)) {
                const source = args.pop();
                const image = source._pixels?.() ?? source;
                const [format,type] = args.splice(-2);
                if (!image.data || format !== this.RGBA || type !== this.UNSIGNED_BYTE)
                    throw Error('Expected an RGBA8 image');
                args.push(image.width,image.height);
                if (op === 'TexImage2D') args.push(0);
                args.push(format,type,image.data);
            }
            if (args.length < index+1) throw Error('Expected raw texture pixels');
            // WebGL 2 also accepts an image source with explicit dimensions.
            if (index === 8 && args[8]?._pixels) {
                const image = args[8]._pixels();
                const i = op === 'TexImage2D' ? 3 : 4;
                if (!image || args[i] !== image.width || args[i+1] !== image.height ||
                    args[6] !== this.RGBA || args[7] !== this.UNSIGNED_BYTE)
                    throw RangeError('Expected a matching RGBA8 image');
                args[8] = image.data;
            }
            if (index === 8 && args[8] && args[6] === this.RGBA && args[7] === this.UNSIGNED_BYTE &&
                (this._flip || this._premultiply)) {
                const pixels = new Uint8Array(bytes(args[8],args[9])).slice();
                const width = args[op === 'TexImage2D' ? 3 : 4];
                const height = args[op === 'TexImage2D' ? 4 : 5];
                const stride = 4 * width;
                if (width <= 0 || height <= 0 || stride * height > pixels.length)
                    throw RangeError('Invalid texture dimensions');
                if (this._flip) {
                    for (let y = 0; y < Math.floor(height / 2); ++y) {
                        const top = y * stride, bottom = (height - y - 1) * stride;
                        const row = pixels.slice(top,top + stride);
                        pixels.copyWithin(top,bottom,bottom + stride);
                        pixels.set(row,bottom);
                    }
                }
                if (this._premultiply) {
                    for (let i = 0; i < pixels.length; i += 4)
                        for (let k = 0; k < 3; ++k)
                            pixels[i+k] = Math.round(pixels[i+k] * pixels[i+3] / 255);
                }
                args.splice(8,2,pixels);
            }
            native(this, op,...args.slice(0,index),bytes(args[index],args[index+1]));
        };
    }
    class WebGLRenderingContext extends GLContext {}
    class WebGL2RenderingContext extends GLContext {}
    Object.assign(globalThis, {WebGLRenderingContext, WebGL2RenderingContext});
    Object.assign(window, {WebGLRenderingContext, WebGL2RenderingContext});
    const isGL = type => type === 'webgl2' || type === 'webgl' || type === 'experimental-webgl';
    globalThis._createWebGL = (element, type, options) => {
        if (!isGL(type)) return null;
        const version = type === 'webgl2' ? 2 : 1;
        const active = element[contextKey];
        if (active) return active._version === version ? active : null;
        const gl = version === 1 ? new WebGLRenderingContext() : new WebGL2RenderingContext();
        gl._version = version;
        gl.canvas = element;
        gl._flip = gl._premultiply = false;
        gl._extensions = {};
        gl._attrs = {alpha:true, depth:true, stencil:true, antialias:!!options?.antialias,
                     premultipliedAlpha:true, preserveDrawingBuffer:true};
        buffers.set(gl, dispatch());
        try { gl._resize(); } catch (e) { console.warn(e.message); return null; }
        gl._attrs.antialias = gl.getParameter(enums.SAMPLES) > 0;
        Object.defineProperty(element, contextKey, {value:gl});
        return gl;
    };
    // Standalone scripts can draw directly to the host canvas or use
    // document canvases. Keep supporting a single unattached Three renderer.
    let fallback;
    function present() {
        const w = window.innerWidth, h = window.innerHeight;
        if (canvas[contextKey]) return canvas[contextKey]._present(0,0,w,h);
        const attached = globalThis.document?.querySelectorAll?.('canvas') ?? [];
        const views = attached.filter(el => el[contextKey] && el.style.display !== 'none');
        if (attached.some(el => el[contextKey])) fallback = null;
        if (!views.length) return fallback?._present(0,0,w,h);
        const total = views.reduce((sum, el) => sum + el.width, 0);
        let x = 0, width = 0;
        for (const el of views) {
            width += el.width;
            const right = Math.round(w * width / total);
            el[contextKey]._present(x,0,right-x,h);
            x = right;
        }
    }
    const original = canvas.getContext;
    canvas.getContext = function(type,options) {
        if (!isGL(type)) return this[contextKey] ? null : original.call(this,type,options);
        const gl = _createWebGL(this,type,options);
        if (gl && !globalThis._presentWebGL) {
            if (this !== canvas) fallback = gl;
            globalThis._presentWebGL = present;
            dispatch('autoPresent');
        }
        return gl;
    };
})();
)JS"
