// MGFX native JavaScript runtime. Use "lib": ["ES2022"] and "types": [].
// Include this file in tsconfig.json or jsconfig.json. No runtime import.
// Optional features depend on the build and backend. See mgfx capabilities --json.

declare const console: Record<"log" | "info" | "debug" | "warn" | "error", (...args: unknown[]) => void>;
declare const performance: { now(): number; readonly timeOrigin: number };
declare function setTimeout(callback: () => void, delay?: number): number;
declare function setInterval(callback: () => void, delay?: number): number;
declare function clearTimeout(id: number): void;
declare function clearInterval(id: number): void;
declare function queueMicrotask(callback: () => void): void;
/** Timestamp in milliseconds. Schedule another callback to keep animating. */
declare function requestAnimationFrame(callback: (timestamp: number) => void): number;
declare function cancelAnimationFrame(id: number): void;
declare function invalidate(): void;
declare function setOverlayRender(callback: (() => void) | null): void;
declare function setImGuiRender(callback: (() => void) | null): void;
declare function setCursor(type: string): void;
declare function showCursor(): void;
declare function hideCursor(): void;

declare namespace MGFX {
    interface Point { x: number; y: number }
    interface Size { width: number; height: number }
    interface Rect { left: number; top: number; right: number; bottom: number }
    interface Region extends Point { w: number; h: number }
    interface Mouse { clientX: number; clientY: number }
    interface MouseButton extends Mouse { button: number }
    interface Pointer { pointerId: number; pointerType: "mouse"; pageX: number; pageY: number }
    interface Key {
        key: string;
        keyCode: number;
        shiftKey: boolean;
        ctrlKey: boolean;
        altKey: boolean;
        metaKey: boolean;
    }
    interface PadEvent { gamepadIndex: number; gamepad: Gamepad | null }
    interface PadButton extends PadEvent { button: number; name: string }
    interface Events {
        mousemove: Mouse;
        mousedown: MouseButton;
        mouseup: MouseButton;
        click: MouseButton;
        pointermove: Pointer & Mouse;
        pointerdown: Pointer & MouseButton;
        pointerup: Pointer & MouseButton;
        wheel: Mouse & { deltaX: number; deltaY: number };
        keydown: Key & { repeat: boolean };
        keyup: Key;
        textinput: { data: string };
        resize: Size;
        blur: {};
        gamepadconnected: PadEvent;
        gamepaddisconnected: PadEvent;
        gamepadbuttondown: PadButton;
        gamepadbuttonup: PadButton;
        gamepadaxismove: PadEvent & { axis: number; name: string; value: number };
        devicemotion: DeviceMotionEvent;
        deviceorientation: DeviceOrientationEvent;
    }
    type Event<K extends keyof Events> = Events[K] & {
        type: K;
        preventDefault(): void;
        defaultPrevented?: boolean;
    };
    type Listener<K extends keyof Events> = (event: Event<K>) => void;
    interface EventTarget {
        addEventListener<K extends keyof Events>(type: K, callback: Listener<K>): string;
        removeEventListener<K extends keyof Events>(type: K, callback: Listener<K> | string): void;
        /** Calls the listeners for event.type, for example to simulate a sensor. */
        dispatchEvent(event: { type: string }): boolean;
    }
    interface Canvas extends EventTarget, Readonly<Size> {
        /** Use ctx for portable Canvas2D drawing. */
        getContext(type: "2d"): CanvasRenderingContext2D | null;
        getContext(type: "webgpu"): GPUCanvasContext | null;
        getContext(type: "webgl" | "experimental-webgl" | "webgl2", options?: object): object | null;
    }
    interface Window extends EventTarget, Size {
        readonly innerWidth: number;
        readonly innerHeight: number;
        readonly devicePixelRatio: number;
        keepAspectRatio: boolean;
        set title(value: string);
        close(): void;
        setCursor: typeof setCursor;
        requestAnimationFrame: typeof requestAnimationFrame;
        cancelAnimationFrame: typeof cancelAnimationFrame;
        ondevicemotion: ((event: DeviceMotionEvent) => void) | null;
        ondeviceorientation: ((event: DeviceOrientationEvent) => void) | null;
        DeviceMotionEvent: typeof DeviceMotionEvent;
        DeviceOrientationEvent: typeof DeviceOrientationEvent;
        screen: typeof screen;
    }
    type Repetition = "repeat" | "repeat-x" | "repeat-y" | "no-repeat";
    type LineCap = "butt" | "round" | "square";
    type LineJoin = "round" | "bevel" | "miter";
    type Align = "start" | "end" | "left" | "center" | "right";
    type Composite = "source-over" | "source-in" | "source-out" | "source-atop"
        | "destination-over" | "destination-in" | "destination-out" | "destination-atop"
        | "lighter" | "copy" | "xor" | "multiply" | "screen" | "overlay" | "darken"
        | "lighten" | "color-dodge" | "color-burn" | "hard-light" | "soft-light"
        | "difference" | "exclusion" | "hue" | "saturation" | "color" | "luminosity";
    type Matrix = [a: number, b: number, c: number, d: number, e: number, f: number];
    type DrawArgs = [dx: number, dy: number] | [dx: number, dy: number, dw: number, dh: number]
        | [sx: number, sy: number, sw: number, sh: number, dx: number, dy: number, dw: number, dh: number];
    interface BasicPath {
        moveTo(x: number, y: number): void;
        lineTo(x: number, y: number): void;
        arc(x: number, y: number, radius: number, startAngle: number, endAngle: number, ccw?: boolean): void;
        rect(x: number, y: number, width: number, height: number): void;
        roundRect(x: number, y: number, width: number, height: number, radius: number): void;
        closePath(): void;
    }
    interface Path extends BasicPath {
        arcTo(x1: number, y1: number, x2: number, y2: number, radius: number): void;
        quadraticCurveTo(cpx: number, cpy: number, x: number, y: number): void;
        bezierCurveTo(cp1x: number, cp1y: number, cp2x: number, cp2y: number, x: number, y: number): void;
        ellipse(x: number, y: number, rx: number, ry: number, rotation: number,
                startAngle: number, endAngle: number, ccw?: boolean): void;
        transform(...matrix: Matrix): void;
    }
    interface Drawing<Paint> extends BasicPath {
        fillStyle: Paint;
        strokeStyle: Paint;
        lineWidth: number;
        lineCap: LineCap;
        lineJoin: LineJoin;
        font: string;
        textAlign: Align;
        textBaseline: "top" | "hanging" | "middle" | "alphabetic" | "ideographic" | "bottom";
        globalAlpha: number;
        globalCompositeOperation: Composite;
        shadowColor: string;
        shadowOffsetX: number;
        shadowOffsetY: number;
        shadowBlur: number;
        save(): void;
        restore(): void;
        translate(x: number, y: number): void;
        scale(x: number, y: number): void;
        rotate(angle: number): void;
        resetTransform(): void;
        beginPath(): void;
        clearRect(x: number, y: number, w: number, h: number): void;
        fillRect(x: number, y: number, w: number, h: number): void;
        strokeRect(x: number, y: number, w: number, h: number): void;
        fillText(text: string, x: number, y: number, maxWidth?: number): void;
        strokeText(text: string, x: number, y: number, maxWidth?: number): void;
        measureText(text: string): { width: number };
    }
}

declare const window: MGFX.Window;
declare const innerWidth: number, innerHeight: number, devicePixelRatio: number;
declare const addEventListener: MGFX.EventTarget["addEventListener"];
declare const removeEventListener: MGFX.EventTarget["removeEventListener"];
declare const canvas: MGFX.Canvas;
declare const ctx: CanvasRenderingContext2D;
declare const overlay: Readonly<MGFX.Size>;
declare const overlayCtx: OverlayRenderingContext2D;

interface OverlayRenderingContext2D extends MGFX.Drawing<string> {
    readonly canvas: typeof overlay;
    fill(): void;
    stroke(): void;
}
interface CanvasRenderingContext2D extends MGFX.Drawing<string | CanvasGradient | CanvasPattern>, MGFX.Path {
    readonly canvas: MGFX.Canvas;
    miterLimit: number;
    lineDashOffset: number;
    getLineDash(): number[];
    setLineDash(segments: number[]): void;
    setTransform(...matrix: MGFX.Matrix): void;
    fill(pathOrRule?: Path2D | "nonzero" | "evenodd"): void;
    stroke(path?: Path2D): void;
    clip(path?: Path2D): void;
    createLinearGradient(x0: number, y0: number, x1: number, y1: number): CanvasGradient;
    createRadialGradient(x0: number, y0: number, r0: number, x1: number, y1: number, r1: number): CanvasGradient;
    createPattern(image: Image, repetition?: MGFX.Repetition): CanvasPattern | null;
    drawImage(image: Image | Offscreen3DTexture, ...args: MGFX.DrawArgs): void;
    drawSVG(svg: SVGImage, x: number, y: number, ...size: [] | [width: number, height: number]): void;
    fillWithShader(shader: RuntimeShader, path: Path2D): void;
    strokeWithShader(shader: RuntimeShader, path: Path2D): void;
    fillRectWithShader(shader: RuntimeShader, x: number, y: number, w: number, h: number): void;
}
interface CanvasGradient { addColorStop(offset: number, color: string): void }
interface CanvasPattern { setTransform(transform: object): void }

interface Path2D extends MGFX.Path {}
declare class Path2D {
    constructor(pathOrSvg?: Path2D | string);
    fillType: "nonzero" | "evenodd" | "inverse-nonzero" | "inverse-evenodd";
    addPath(path: Path2D): void;
    conicTo(cpx: number, cpy: number, x: number, y: number, weight?: number): void;
    rMoveTo(dx: number, dy: number): void;
    rLineTo(dx: number, dy: number): void;
    rQuadraticCurveTo(dcpx: number, dcpy: number, dx: number, dy: number): void;
    rBezierCurveTo(dcp1x: number, dcp1y: number, dcp2x: number, dcp2y: number, dx: number, dy: number): void;
    rConicTo(dcpx: number, dcpy: number, dx: number, dy: number, weight?: number): void;
    addCircle(cx: number, cy: number, radius: number): void;
    addOval(x: number, y: number, width: number, height: number): void;
    addArc(x: number, y: number, width: number, height: number, startAngle: number, sweepAngle: number): void;
    addPolygon(points: number[] | [number, number][], close?: boolean): void;
    isEmpty(): boolean;
    getBounds(): MGFX.Rect & MGFX.Size;
    getTightBounds(): MGFX.Rect & MGFX.Size;
    getLastPoint(): MGFX.Point | undefined;
    countPoints(): number;
    countVerbs(): number;
    contains(x: number, y: number): boolean;
    reset(): void;
    offset(dx: number, dy: number): void;
    reverse(): void;
    op(other: Path2D, operation: "union" | "difference" | "intersect" | "xor" | "reverseDifference"): boolean;
    static unite(a: Path2D, b: Path2D): Path2D | null;
    static intersect(a: Path2D, b: Path2D): Path2D | null;
    static subtract(a: Path2D, b: Path2D): Path2D | null;
    static exclude(a: Path2D, b: Path2D): Path2D | null;
    simplify(): boolean;
    strokeToFill(width?: number, cap?: MGFX.LineCap, join?: MGFX.LineJoin, miterLimit?: number): Path2D | null;
    toSVGString(): string;
    getPoints(): MGFX.Point[];
}

declare namespace MGFX {
    type ShaderType = "shader" | "colorFilter" | "blender";
    interface RawShader { readonly __rawShader: unique symbol }
    type ImageEvent<K extends "load" | "error"> = { type: K; target: Image };
    type MimeType = "image/png" | "image/jpeg";
}

declare const UniformType: {
    Float: 0; Float2: 1; Float3: 2; Float4: 3; Float2x2: 4; Float3x3: 5; Float4x4: 6;
    Int: 7; Int2: 8; Int3: 9; Int4: 10;
};
/** Compiles SkSL. Compilation errors throw. */
declare class RuntimeShader {
    constructor(skslSource: string, type?: MGFX.ShaderType);
    static fromFile(path: string, type?: MGFX.ShaderType): RuntimeShader;
    static fromResource(path: string, type?: MGFX.ShaderType): RuntimeShader;
    readonly isValid: boolean;
    readonly source: string;
    getUniforms(): { name: string; type: typeof UniformType[keyof typeof UniformType]; count: number; isColor: boolean }[];
    setUniform(name: string, value: number, ...values: number[]): this;
    setUniformInt(name: string, value: number, ...values: number[]): this;
    setColor(name: string, r: number, g: number, b: number, a?: number): this;
    clearUniforms(): this;
    setChildShader(name: string, child: RuntimeShader | MGFX.RawShader): this;
    makeChildShader(): MGFX.RawShader | null;
    clearChildShaders(): this;
    draw(x?: number, y?: number, width?: number, height?: number): this;
    drawFullscreen(): this;
    destroy(): void;
}
declare const postprocess: {
    enabled: boolean;
    addEffect(name: string, params?: Record<string, number>): boolean;
    removeEffect(name: string): void;
    clearEffects(): void;
    setEffectParam(effectName: string, paramName: string, value: number): void;
    setEffectEnabled(effectName: string, enabled: boolean): void;
    isEffectEnabled(effectName: string): boolean;
    setTime(time: number): void;
    getAvailableEffects(): string[];
    getActiveEffects(): string[];
    setResolution(width: number, height: number): void;
};

declare class Image {
    constructor(width?: number, height?: number);
    src: string;
    width: number;
    height: number;
    readonly naturalWidth: number;
    readonly naturalHeight: number;
    readonly complete: boolean;
    onload: ((event: MGFX.ImageEvent<"load">) => void) | null;
    onerror: ((error: Error & MGFX.ImageEvent<"error">) => void) | null;
    addEventListener<K extends "load" | "error">(type: K, callback: (event: MGFX.ImageEvent<K>) => void): void;
    removeEventListener<K extends "load" | "error">(type: K, callback: (event: MGFX.ImageEvent<K>) => void): void;
}
declare const HTMLImageElement: typeof Image;
declare function loadImageData(path: string | ArrayBuffer): (MGFX.Size & { data: Uint8Array }) | null;
declare class SVGImage {
    static load(path: string): Promise<SVGImage>;
    static fromString(svgContent: string): SVGImage;
    readonly width: number;
    readonly height: number;
    readonly loaded: boolean;
    setContainerSize(width: number, height: number): void;
    dispose(): void;
}
declare class FrameCapture {
    constructor(windowId?: number);
    readonly isPending: boolean;
    readonly isReady: boolean;
    readonly width: number;
    readonly height: number;
    readonly bytesPerRow: number;
    request(region?: MGFX.Region | null): boolean;
    clearReady(): void;
    saveToFile(path: string, quality?: number, region?: MGFX.Region | null): boolean;
    getDataURL(mimeType?: MGFX.MimeType, quality?: number): string | null;
    captureFrame(options?: { mimeType?: MGFX.MimeType; quality?: number; region?: MGFX.Region }):
        Promise<MGFX.Size & { dataURL: string }>;
    saveToFileAsync(path: string, quality?: number, region?: MGFX.Region | null): Promise<string>;
    destroy(): void;
}
/** Local movie playback when capabilities.features.videoPlayback is true. */
declare class VideoPlayer {
    readonly frame: Image;
    readonly error: string;
    readonly paused: boolean;
    readonly ended: boolean;
    readonly position: number;
    readonly duration: number;
    open(path: string, autoplay?: boolean): boolean;
    /** Poll once per animation frame, including while paused. */
    update(): boolean;
    play(): void;
    pause(): void;
    seek(seconds: number): boolean;
    setLooping(enabled: boolean): void;
    setVolume(volume: number): void;
    close(): void;
}
declare class CameraCapture {
    static enumerate(): { id: number; name: string }[];
    open(deviceId?: number): boolean;
    readonly isApproved: boolean;
    readonly permissionState: "pending" | "approved" | "denied";
    readonly width: number;
    readonly height: number;
    updateFrame(): boolean;
    draw(...args: MGFX.DrawArgs): void;
    makeShader(): MGFX.RawShader | null | -1;
    close(): void;
    destroy(): void;
}

declare const FontManager: {
    enumerateFamilies(): string[];
    getStyles(family: string): { name: string; weight: number; width: number; italic: boolean }[];
};
declare class TextStyle {
    constructor(options?: Partial<TextStyle>);
    fontFamily: string;
    fontSize: number;
    color: string;
    bold: boolean;
    italic: boolean;
    decoration: string;
    decorationColor: string;
    letterSpacing: number;
    wordSpacing: number;
    backgroundColor: string;
}
declare class ParagraphBuilder {
    constructor(options?: {
        textAlign?: MGFX.Align | "justify"; textDirection?: "ltr" | "rtl";
        maxLines?: number; ellipsis?: string; lineHeight?: number;
    });
    static registerFont(path: string, familyName: string): boolean;
    pushStyle(style: Partial<TextStyle>): void;
    pop(): void;
    addText(text: string): void;
    build(): Paragraph;
    reset(): void;
    dispose(): void;
}
interface Paragraph extends Readonly<MGFX.Size> {
    layout(width: number): void;
    paint(x: number, y: number): void;
    readonly minIntrinsicWidth: number;
    readonly maxIntrinsicWidth: number;
    readonly longestLine: number;
    readonly alphabeticBaseline: number;
    readonly lineCount: number;
    getLineMetrics(): (MGFX.Size & {
        ascent: number; descent: number; left: number; startIndex: number; endIndex: number;
    })[];
    getGlyphPositionAtCoordinate(x: number, y: number): number;
    dispose(): void;
}
declare class TextInput {
    constructor(options?: { multiline?: boolean; fontFamily?: string; fontSize?: number; width?: number; placeholder?: string });
    text: string;
    focused: boolean;
    readonly width: number;
    readonly height: number;
    hasSelection(): boolean;
    selectAll(): void;
    onMouseDown(x: number, y: number): boolean;
    onMouseDrag(x: number, y: number): boolean;
    onMouseUp(x: number, y: number): boolean;
    onKeyDown(key: string, shift?: boolean, ctrl?: boolean, alt?: boolean, meta?: boolean): boolean;
    onTextInput(text: string): boolean;
    paint(x: number, y: number): void;
    dispose(): void;
}

declare namespace MGFX {
    interface ClockState {
        timeMs: number;
        bpm: number;
        beat: number;
        phase: number;
        quantum: number;
        playing: boolean;
        transportTimeMs: number;
        linkEnabled: boolean;
        peers: number;
        startStopSync: boolean;
    }
    interface BeatClock {
        readonly linkAvailable: boolean;
        capture(): ClockState;
        /** Returns undefined for an invalid quantum or time offset. */
        capture(quantum: number, offsetMs?: number): ClockState | undefined;
        setTempo(bpm: number): boolean;
        setPlaying(playing: boolean): void;
        setLinkEnabled(enabled: boolean): boolean;
        setStartStopSync(enabled: boolean): boolean;
    }
    interface WindowOptions extends Partial<Point>, Partial<Size> {
        title?: string;
        popup?: boolean;
        transparent?: boolean;
        resizable?: boolean;
        borderless?: boolean;
        alwaysOnTop?: boolean;
        hidden?: boolean;
        minimized?: boolean;
        maximized?: boolean;
        fullscreen?: boolean;
        utility?: boolean;
        notFocusable?: boolean;
        centered?: boolean;
    }
    interface WidgetOptions extends Partial<Point>, Partial<Size> { w?: number; h?: number }
    interface ControlOptions extends WidgetOptions { paramIndex?: number }
    interface WidgetStyle { fgColor?: number; bgColor?: number; frameColor?: number; roundness?: number }
    type Samples = number[] | Float32Array;
    type Color = "background" | "backgroundAlt" | "surface" | "surfaceAlt" | "text" | "textDim"
        | "textDisabled" | "accent" | "accentAlt" | "success" | "warning" | "error" | "info"
        | "controlBg" | "controlFg" | "controlFrame" | "controlHighlight"
        | "red" | "orange" | "yellow" | "green" | "cyan" | "blue" | "purple" | "pink";
    type ThemeName = "dark" | "light";
}
declare const Theme: Readonly<Record<Exclude<MGFX.Color, "controlFrame" | "controlHighlight">, string>> & {
    readonly current: MGFX.ThemeName;
    readonly colors: Record<MGFX.Color, string>;
    themes: Record<MGFX.ThemeName, Record<MGFX.Color, string>>;
    argb: Record<MGFX.ThemeName, Record<MGFX.Color, number>>;
    getArgb(colorName: MGFX.Color): number;
    set(themeName: MGFX.ThemeName): boolean;
};
interface MgfxParameterSpec {
    readonly name: string;
    readonly default: number;
    readonly min: number;
    readonly max: number;
}
interface MgfxParameter extends MgfxParameterSpec {
    value: number;
    valueOf(): number;
    toJSON(): number;
}
declare const mgfx: {
    /** Optional JSON-serializable state for stdio inspection. */
    inspect?: () => unknown;
    param(name: string, options: { default: number; min?: number; max?: number }): MgfxParameter;
    /** Initialise once per key. With mgfx run --live, plain data and typed arrays
     * survive reloads. Change the key to start with a new data layout. */
    state<T>(name: string, init: () => T): T;
    readonly params: {
        visible: boolean;
        list(): (MgfxParameterSpec & { value: number })[];
        values(): Record<string, number>;
        apply(values: Record<string, number>): void;
        reset(): void;
    };
    readonly clock: MGFX.BeatClock;
    readonly root: MgfxContainer;
    rect(x: number, y: number, w: number, h: number): MGFX.Rect;
    getWidgetByTag(tag: number): MgfxWidget | null;
    createWindow(options?: MGFX.WindowOptions): MgfxWindow | null;
    destroyWindow(windowOrId: MgfxWindow | number): void;
    getWindowCount(): number;
    hasWebView(): boolean;
};
interface MgfxWindow extends Readonly<MGFX.Size> {
    readonly id: number;
    readonly position: MGFX.Point | undefined;
    readonly size: MGFX.Size | undefined;
    readonly displayScale: number;
    readonly isValid: boolean;
    readonly isVisible: boolean;
    readonly isMinimized: boolean;
    readonly isMaximized: boolean;
    readonly isFullscreen: boolean;
    readonly hasFocus: boolean;
    set title(value: string);
    setPosition(x: number, y: number): this;
    setSize(width: number, height: number): this;
    close(): void;
    invalidate(): void;
    setRenderCallback(callback: ((timestamp: number) => void) | null): this;
    onClick(callback: ((x: number, y: number) => void) | null): this;
    onMouseMove(callback: ((x: number, y: number) => void) | null): this;
    onKeyDown(callback: ((event: MGFX.Key & { repeat: boolean }) => void) | null): this;
    onKeyUp(callback: ((event: MGFX.Key & { repeat: boolean }) => void) | null): this;
    onFocus(callback: (() => void) | null): this;
    onBlur(callback: (() => void) | null): this;
    onResize(callback: ((width: number, height: number) => void) | null): this;
    show(): this;
    hide(): this;
    minimize(): this;
    maximize(): this;
    restore(): this;
    setFullscreen(fullscreen: boolean): this;
    focus(): this;
    raise(): this;
    destroy(): void;
}
declare class MgfxWebView {
    constructor(window: MgfxWindow, config?: {
        opaque?: boolean; enableDevTools?: boolean; customUrlScheme?: string; webRoot?: string;
    });
    readonly windowId: number;
    readonly isValid: boolean;
    loadHTML(html: string): this;
    loadURL(url: string): this;
    loadFile(path: string): this;
    reload(): this;
    evaluateJS(script: string, callback?: (result: string) => void): this;
    onReady(callback: () => void): this;
    onLoaded(callback: () => void): this;
    onMessage(callback: (message: string) => void): this;
    setBounds(x: number, y: number, width: number, height: number): this;
    hide(hidden?: boolean): this;
    show(): this;
    destroy(): void;
}
declare class PopupMenu {
    constructor(title?: string);
    addItem(text: string, tag?: number, options?: { disabled?: boolean; checked?: boolean }): this;
    addDisabledItem(text: string, tag?: number): this;
    addCheckedItem(text: string, tag?: number): this;
    addSeparator(): this;
    addTitle(text: string): this;
    addSubmenu(text: string, submenu: PopupMenu, tag?: number): this;
    setChecked(index: number, checked: boolean): this;
    setDisabled(index: number, disabled: boolean): this;
    setRadioChecked(index: number): this;
    readonly itemCount: number;
    clear(): this;
    show(x: number, y: number): { index: number; tag: number };
    showAnchored(anchor: MGFX.Point & MGFX.Size, preferBelow?: boolean): { index: number; tag: number };
    destroy(): void;
}

interface MgfxWidget {
    get bounds(): MGFX.Rect & MGFX.Size;
    set bounds(value: MGFX.WidgetOptions & { left?: number; top?: number });
    tag: number;
    name: string;
    hidden: boolean;
    disabled: boolean;
    value: number;
    readonly paramIndex: number;
    style: MGFX.WidgetStyle;
    onValueChange: ((value: number, widget: this) => void) | null;
    setDirty(): void;
}
interface MgfxContainer extends MgfxWidget {
    createKnob(options?: MGFX.ControlOptions): MgfxWidget;
    createSVGKnob(options: MGFX.ControlOptions & { svg: SVGImage; rotationRange?: number; startAngle?: number }): MgfxSVGKnob | null;
    createSlider(options?: MGFX.ControlOptions): MgfxWidget;
    createSwitch(options?: MGFX.ControlOptions & { numStates?: number }): MgfxWidget;
    createButton(options?: MGFX.WidgetOptions & { label?: string }): MgfxWidget;
    createScope(options?: MGFX.WidgetOptions & { bufferSize?: number }): MgfxScope;
    createSpectrum(options?: MGFX.WidgetOptions & { numBins?: number }): MgfxSpectrum;
    createLEDMeter(options?: MGFX.WidgetOptions & { numSegments?: number }): MgfxMeter;
    createDisplay(options?: MGFX.WidgetOptions & { historySize?: number }): MgfxDisplay;
}
interface MgfxSVGKnob extends MgfxWidget {
    set rotationRange(degrees: number);
    set startAngle(degrees: number);
}
interface MgfxScope extends MgfxWidget {
    pushSamples(data: MGFX.Samples): void;
    pushSamplesStereo(left: MGFX.Samples, right: MGFX.Samples): void;
    set showGrid(enabled: boolean);
    set lineColor(color: number);
    set mode(mode: number);
}
interface MgfxSpectrum extends MgfxWidget {
    setData(data: MGFX.Samples): void;
    set frequencyScale(scale: number);
    setRangeDB(min: number, max: number): void;
    set peakHold(enabled: boolean);
    set displayStyle(style: number);
    setGradient(low: number, high: number): void;
}
interface MgfxMeter extends MgfxWidget {
    setValue(dB: number): void;
    setRange(min: number, max: number): void;
    set direction(direction: number);
    setThresholds(mid: number, high: number): void;
}
interface MgfxDisplay extends MgfxWidget {
    pushValue(value: number): void;
    setRange(min: number, max: number): void;
    set filled(enabled: boolean);
}

declare const imgui: {
    Cond: Record<"None" | "Always" | "Once" | "FirstUseEver" | "Appearing", number>;
    WindowFlags: Record<"None" | "NoTitleBar" | "NoResize" | "NoMove" | "NoScrollbar" | "NoScrollWithMouse"
        | "NoCollapse" | "AlwaysAutoResize" | "NoBackground" | "NoSavedSettings" | "NoMouseInputs"
        | "MenuBar" | "HorizontalScrollbar" | "NoFocusOnAppearing" | "NoBringToFrontOnFocus"
        | "AlwaysVerticalScrollbar" | "AlwaysHorizontalScrollbar" | "NoNavInputs" | "NoNavFocus"
        | "UnsavedDocument" | "NoNav" | "NoDecoration" | "NoInputs", number>;
    begin(name: string, flags?: number): boolean;
    end(): void;
    text(text: string): void;
    textColored(rgba: number[], text: string): void;
    textDisabled(text: string): void;
    button(label: string, width?: number, height?: number): boolean;
    smallButton(label: string): boolean;
    checkbox(label: string, value: boolean): boolean;
    sliderFloat(label: string, value: number, min: number, max: number): number;
    sliderInt(label: string, value: number, min: number, max: number): number;
    inputText(label: string, value: string, maxLen?: number): string;
    combo(label: string, index: number, items: string[]): number;
    colorEdit3(label: string, rgb: number[]): [number, number, number];
    colorEdit4(label: string, rgba: number[]): [number, number, number, number];
    progressBar(fraction: number, width?: number, height?: number, overlay?: string): void;
    separator(): void;
    sameLine(offset?: number, spacing?: number): void;
    spacing(): void;
    newLine(): void;
    indent(width?: number): void;
    unindent(width?: number): void;
    treeNode(label: string): boolean;
    treePop(): void;
    collapsingHeader(label: string, flags?: number): boolean;
    setNextWindowPos(x: number, y: number, cond?: number): void;
    setNextWindowSize(width: number, height: number, cond?: number): void;
    isItemHovered(): boolean;
    isItemClicked(button?: number): boolean;
    isItemActive(): boolean;
    beginTooltip(): boolean;
    endTooltip(): void;
    setTooltip(text: string): void;
}

declare const screen: {
    /** Degrees that the picture is turned on a phone or tablet: 0, 90, 180 or 270. Always 0 on a laptop. */
    readonly orientation: { readonly angle: number };
};

/** Motion sensors of the device itself. One event with null values means there is no sensor. */
declare class DeviceMotionEvent {
    constructor(type: string, init?: {
        acceleration?: Partial<DeviceMotionVector>;
        accelerationIncludingGravity?: Partial<DeviceMotionVector>;
        rotationRate?: Partial<DeviceMotionRate>;
        interval?: number;
    });
    readonly type: string;
    /** Metres per second squared, without gravity. */
    readonly acceleration: DeviceMotionVector | null;
    /** x right, y up the screen (on a laptop towards the hinge), z out of it: 9.8 on z when flat. */
    readonly accelerationIncludingGravity: DeviceMotionVector | null;
    /** Degrees per second around x (alpha), y (beta) and z (gamma). */
    readonly rotationRate: DeviceMotionRate | null;
    /** Milliseconds between two readings. */
    readonly interval: number;
    static requestPermission(): Promise<"granted" | "denied">;
}
interface DeviceMotionVector { x: number | null; y: number | null; z: number | null }
interface DeviceMotionRate { alpha: number | null; beta: number | null; gamma: number | null }
declare class DeviceOrientationEvent {
    constructor(type: string, init?: Partial<DeviceMotionRate> & { absolute?: boolean });
    readonly type: string;
    /** Degrees around z, 0 to 360 from an arbitrary start. */
    readonly alpha: number | null;
    /** Degrees around x, -180 to 180: positive with the far edge raised. */
    readonly beta: number | null;
    /** Degrees around y, -90 to 90: positive with the left edge raised. */
    readonly gamma: number | null;
    readonly absolute: boolean;
    static requestPermission(): Promise<"granted" | "denied">;
}

interface Gamepad {
    id: string;
    index: number;
    connected: boolean;
    mapping: "standard";
    timestamp: number;
    name: string;
    type: string;
    playerIndex: number;
    wireless: boolean;
    hasLED: boolean;
    hasAccelerometer: boolean;
    hasGyroscope: boolean;
    buttons: { pressed: boolean; touched: boolean; value: number }[];
    axes: [number, number, number, number];
    triggers: [number, number];
    extraButtons: Record<string, boolean>;
    touch: { down: boolean; x: number; y: number; pressure: number };
    touchpads: number;
    battery: { state: "battery" | "charging" | "charged" | "wired" | "unknown"; level: number | null };
    vibrationActuator: {
        type: "dual-rumble";
        effects: string[];
        playEffect(type: "dual-rumble" | "trigger-rumble", params?: {
            duration?: number; startDelay?: number; strongMagnitude?: number; weakMagnitude?: number;
            leftTrigger?: number; rightTrigger?: number;
        }): Promise<"complete" | "preempted">;
        reset(): Promise<"complete">;
    } | null;
    setLED(r: number, g: number, b: number): boolean;
    setPlayerIndex(n: number): boolean;
    enableSensor(name: "gyroscope" | "accelerometer", enabled?: boolean): boolean;
    sensor(name: "gyroscope" | "accelerometer"): [number, number, number] | null;
}
interface VirtualGamepad {
    id: number;
    setButton(button: string, down: boolean): boolean;
    setAxis(axis: "leftx" | "lefty" | "rightx" | "righty" | "lefttrigger" | "righttrigger", value: number): boolean;
    setTouch(down: boolean, x: number, y: number): boolean;
    detach(): boolean;
}
interface MIDIMessageEvent { type: "midimessage"; data: Uint8Array; timeStamp: number }
interface MIDIConnectionEvent { type: "statechange"; port: MIDIInput | MIDIOutput; timeStamp: number }
interface MIDIEvents<E = { statechange: MIDIConnectionEvent }> {
    onstatechange: ((event: MIDIConnectionEvent) => void) | null;
    addEventListener<K extends keyof E>(type: K, callback: (event: E[K]) => void, options?: { once?: boolean }): void;
    removeEventListener<K extends keyof E>(type: K, callback: (event: E[K]) => void): void;
}
interface MIDIPort {
    id: string;
    name: string;
    manufacturer: string;
    version: string;
    state: "connected" | "disconnected";
    connection: "open" | "closed" | "pending";
    open(): Promise<this>;
    close(): Promise<this>;
}
interface MIDIInput extends MIDIPort, MIDIEvents<{ statechange: MIDIConnectionEvent; midimessage: MIDIMessageEvent }> {
    type: "input";
    onmidimessage: ((event: MIDIMessageEvent) => void) | null;
}
interface MIDIOutput extends MIDIPort, MIDIEvents {
    type: "output";
    send(data: number[] | Uint8Array, timestamp?: number): void;
    clear(): void;
}
interface MIDIAccess extends MIDIEvents {
    inputs: Map<string, MIDIInput>;
    outputs: Map<string, MIDIOutput>;
    sysexEnabled: false;
}
declare const navigator: {
    readonly userAgent: string;
    readonly gpu?: GPU;
    getGamepads(): (Gamepad | null)[];
    /** Available after gamepad initialization. */
    attachVirtualGamepad(name?: string, type?: string): VirtualGamepad | null;
    addGamepadMappings(text: string): number;
    requestMIDIAccess?(options?: { sysex?: boolean }): Promise<MIDIAccess>;
    mediaDevices?: {
        enumerateDevices(): Promise<{ deviceId: string; kind: "audioinput"; label: string }[]>;
        getUserMedia(constraints: { audio: boolean | object; video?: false }): Promise<MediaStream>;
    };
};

/** Fire-and-forget sound effects. */
declare class Audio {
    static load(path: string): Audio;
    static setMasterVolume(volume: number): void;
    static getMasterVolume(): number;
    static stopAll(): void;
    static getLastError(): string;
    readonly isValid: boolean | null;
    readonly duration: number;
    play(volume?: number): void;
    unload(): void;
}

// Web Audio in LabSound builds and in browsers.
declare class AudioContext {
    constructor(options?: { sampleRate?: 48000 });
    readonly sampleRate: number;
    readonly currentTime: number;
    readonly state: "suspended" | "running" | "closed";
    readonly destination: AudioNode;
    readonly audioWorklet: { addModule(url: string): Promise<void> };
    resume(): Promise<void>;
    suspend(): Promise<void>;
    close(): Promise<void>;
    createGain(): GainNode;
    createOscillator(): OscillatorNode;
    createStereoPanner(): StereoPannerNode;
    createDynamicsCompressor(): DynamicsCompressorNode;
    createBiquadFilter(): BiquadFilterNode;
    createAnalyser(): AnalyserNode;
    createBufferSource(): AudioBufferSourceNode;
    createBuffer(numberOfChannels: number, length: number, sampleRate: number): AudioBuffer;
    createMediaStreamSource(stream: MediaStream): MediaStreamAudioSourceNode;
    decodeAudioData(data: ArrayBuffer, success?: (buffer: AudioBuffer) => void, failure?: (err: Error) => void): Promise<AudioBuffer>;
}
interface AudioParam {
    value: number;
    readonly defaultValue: number;
    setValueAtTime(value: number, time: number): this;
    linearRampToValueAtTime(value: number, time: number): this;
    exponentialRampToValueAtTime(value: number, time: number): this;
    setTargetAtTime(value: number, time: number, constant: number): this;
    cancelScheduledValues(time: number): this;
}
declare class AudioNode {
    constructor(context: AudioContext);
    readonly context: AudioContext;
    channelCount: number;
    readonly numberOfInputs: number;
    readonly numberOfOutputs: number;
    connect<T extends AudioNode>(dest: T, output?: number, input?: number): T;
    connect(dest: AudioParam, output?: number, input?: number): void;
    disconnect(dest?: AudioParam | AudioNode): void;
}
declare class GainNode extends AudioNode { readonly gain: AudioParam }
declare class StereoPannerNode extends AudioNode { readonly pan: AudioParam }
declare class OscillatorNode extends AudioNode {
    type: "sine" | "triangle" | "sawtooth" | "square";
    readonly frequency: AudioParam;
    readonly detune: AudioParam;
    start(time?: number): void;
    stop(time?: number): void;
}
declare class DynamicsCompressorNode extends AudioNode {
    readonly reduction: number;
    readonly threshold: AudioParam;
    readonly knee: AudioParam;
    readonly ratio: AudioParam;
    readonly attack: AudioParam;
    readonly release: AudioParam;
}
declare class BiquadFilterNode extends AudioNode {
    type: "lowpass" | "highpass" | "bandpass" | "lowshelf" | "highshelf" | "peaking" | "notch" | "allpass";
    readonly frequency: AudioParam;
    readonly Q: AudioParam;
    readonly gain: AudioParam;
    readonly detune: AudioParam;
}
declare class AnalyserNode extends AudioNode {
    fftSize: number;
    minDecibels: number;
    maxDecibels: number;
    smoothingTimeConstant: number;
    readonly frequencyBinCount: number;
    getByteFrequencyData(data: Uint8Array): void;
    getFloatFrequencyData(data: Float32Array): void;
    getByteTimeDomainData(data: Uint8Array): void;
    getFloatTimeDomainData(data: Float32Array): void;
}
declare class AudioBuffer {
    constructor(options: { numberOfChannels?: number; length: number; sampleRate: number });
    readonly numberOfChannels: number;
    readonly length: number;
    readonly duration: number;
    readonly sampleRate: number;
    getChannelData(index: number): Float32Array;
}
declare class AudioBufferSourceNode extends AudioNode {
    readonly playbackRate: AudioParam;
    readonly detune: AudioParam;
    buffer: AudioBuffer | null;
    loop: boolean;
    onended?: () => void;
    addEventListener(type: "ended", callback: () => void): void;
    removeEventListener(type: "ended", callback: () => void): void;
    start(time?: number, offset?: number, duration?: number): void;
    stop(time?: number): void;
}
type ResonanceAudioMaterial =
    | "transparent" | "acoustic-ceiling-tiles" | "brick-bare" | "brick-painted" | "concrete-block-coarse"
    | "concrete-block-painted" | "curtain-heavy" | "fiber-glass-insulation" | "glass-thin" | "glass-thick" | "grass"
    | "linoleum-on-concrete" | "marble" | "metal" | "parquet-on-concrete" | "plaster-rough" | "plaster-smooth"
    | "plywood-panel" | "polished-concrete-or-tile" | "sheet-rock" | "water-or-ice-surface" | "wood-ceiling"
    | "wood-panel" | "uniform";
type ResonanceAudioVector = ArrayLike<number> & Iterable<number>;
/** A column-major 4x4 matrix such as a three.js `matrixWorld`. Its -z axis is forward. */
type ResonanceAudioMatrix = ArrayLike<number> | { elements: ArrayLike<number> };
type ResonanceAudioRolloff = "logarithmic" | "linear" | "none";
interface ResonanceAudioSource {
    /** Connect the sound to this node. It is mixed down to mono. */
    readonly input: GainNode;
    setPosition(x: number, y: number, z: number): void;
    /** Only heard with a directivity pattern. */
    setOrientation(forwardX: number, forwardY: number, forwardZ: number, upX: number, upY: number, upZ: number): void;
    setFromMatrix(matrix: ResonanceAudioMatrix): void;
    setGain(gain: number): void;
    /** Default: logarithmic */
    setRolloff(rolloff: ResonanceAudioRolloff): void;
    /** Default: 1 m */
    setMinDistance(distance: number): void;
    /** Default: 1000 m */
    setMaxDistance(distance: number): void;
    /** alpha: 0 for all directions, 0.5 for a cardioid, 1 for a figure of eight. sharpness: from 1. */
    setDirectivityPattern(alpha: number, sharpness?: number): void;
    /** Angle that the source spans, 0 to 360 degrees */
    setSourceWidth(degrees: number): void;
    /** 0 for nothing in the way, and about 1 for each solid object that is. */
    setOcclusion(intensity: number): void;
    /** Boost of a source closer than 1 m, 0 to 9 */
    setNearFieldGain(gain: number): void;
    /** How much of the source reaches the room's reflections and reverb */
    setRoomGain(gain: number): void;
    /** Frees the source for another createSource(). */
    destroy(): void;
}
/**
 * Binaural spatial audio for headphones, with the API of Google's resonance-audio web SDK. In browsers and
 * LabSound builds. Distances are in metres, x is right, y up and -z forward.
 */
declare class ResonanceAudio {
    constructor(context: AudioContext, options?: {
        /** 1 to 256, allocated up front. Default: 32 */
        maxSources?: number;
        /** Default: 3, the most precise */
        ambisonicOrder?: 1 | 2 | 3;
        /**
         * Binaural filters. "sadie" and "direct" are anechoic HRTFs. "ambient" and "reverberant" include the
         * reflections of a room, on top of the one of setRoomProperties(), and take several times the CPU.
         * Default: "ambient"
         */
        profile?: "sadie" | "direct" | "ambient" | "reverberant";
        listenerPosition?: ResonanceAudioVector;
        listenerForward?: ResonanceAudioVector;
        listenerUp?: ResonanceAudioVector;
        dimensions?: { width: number; height: number; depth: number };
        materials?: Partial<Record<"left" | "right" | "down" | "up" | "front" | "back", ResonanceAudioMaterial>>;
    });
    readonly maxSources: number;
    /**
     * Resolves when the scene can be heard: at once, except in browsers, which load the renderer first.
     * Rejects if that fails. Everything else can be used before.
     */
    readonly ready: Promise<void>;
    readonly output: GainNode;
    createSource(options?: {
        position?: ResonanceAudioVector; forward?: ResonanceAudioVector; up?: ResonanceAudioVector;
        gain?: number; rolloff?: ResonanceAudioRolloff; minDistance?: number; maxDistance?: number;
        alpha?: number; sharpness?: number; sourceWidth?: number;
        occlusion?: number; nearFieldGain?: number; roomGain?: number;
    }): ResonanceAudioSource;
    setListenerPosition(x: number, y: number, z: number): void;
    setListenerOrientation(forwardX: number, forwardY: number, forwardZ: number, upX: number, upY: number, upZ: number): void;
    setListenerFromMatrix(matrix: ResonanceAudioMatrix): void;
    /** A box around `position`, by default the origin. Without dimensions there is no room. Walls are transparent by default. */
    setRoomProperties(
        dimensions?: { width: number; height: number; depth: number },
        materials?: Partial<Record<"left" | "right" | "down" | "up" | "front" | "back", ResonanceAudioMaterial>>,
        options?: {
            position?: ResonanceAudioVector; reflectionGain?: number; reverbGain?: number;
            /** Multiplies the decay time that follows from the materials */
            reverbTime?: number;
            /** Above 0, high frequencies decay more slowly */
            reverbBrightness?: number;
        }): void;
}
declare class AudioWorkletNode extends AudioNode {
    constructor(context: AudioContext, name: string, options?: {
        numberOfInputs?: 0 | 1; numberOfOutputs?: 1; outputChannelCount?: number[];
        parameterData?: Record<string, number>; processorOptions?: unknown;
    });
    readonly parameters: Map<string, { value: number }>;
    readonly port: { postMessage(data: unknown): void; close(): void; onmessage?: (event: { data: unknown }) => void };
}
interface MediaStreamTrack { readonly kind: "audio"; readonly readyState: "live" | "ended"; stop(): void }
interface MediaStream {
    readonly active: boolean;
    getTracks(): MediaStreamTrack[];
    getAudioTracks(): MediaStreamTrack[];
}
declare class MediaStreamAudioSourceNode extends AudioNode {
    constructor(context: AudioContext, options: { mediaStream: MediaStream });
    readonly mediaStream: MediaStream;
}

// Native surface and supported WebGPU operations.
declare namespace MGFX {
    interface Surface extends Canvas {
        width: number;
        height: number;
        readonly clientWidth: number;
        readonly clientHeight: number;
        style: Record<string, string>;
        getBoundingClientRect(): Point & Size & Rect;
        setPointerCapture(id: number): void;
        hasPointerCapture(id: number): boolean;
        releasePointerCapture(id: number): void;
    }
    interface Document extends EventTarget {
        body: { appendChild<T>(element: T): T };
        createElement(tag: "img"): Image;
        createElement(tag: "canvas"): Surface;
        createElementNS(namespace: string | null, tag: "img"): Image;
        createElementNS(namespace: string | null, tag: "canvas"): Surface;
        getElementById(id: string): Surface | null;
        querySelector(selector: "canvas"): Surface;
        querySelector(selector: string): Surface | null;
    }
    interface Window { document: Document }
    type Extent = (Size & { depthOrArrayLayers?: number }) | [number, number, number?];
    type GPUHandle<Kind extends string> = { readonly __kind: Kind };
    interface ShaderStage { module: GPUShaderModule; entryPoint?: string; constants?: Record<string, number> }
    interface RenderPipeline {
        label?: string;
        layout?: GPUPipelineLayout | "auto";
        vertex: ShaderStage & { buffers?: object[] };
        fragment?: ShaderStage & { targets: ({ format: string; blend?: object; writeMask?: number } | null)[] };
        primitive?: { topology?: string; frontFace?: string; cullMode?: string; stripIndexFormat?: string };
        depthStencil?: object;
        multisample?: { count?: number; mask?: number; alphaToCoverageEnabled?: boolean };
    }
    interface TextureCopy { texture: GPUTexture; mipLevel?: number; origin?: number[] | Partial<Point & { z: number }> }
    interface DataLayout { offset?: number; bytesPerRow?: number; rowsPerImage?: number }
    interface RenderCommands {
        setPipeline(pipeline: GPURenderPipeline): void;
        setVertexBuffer(slot: number, buffer: GPUBuffer, offset?: number, size?: number): void;
        setIndexBuffer(buffer: GPUBuffer, format: "uint16" | "uint32", offset?: number, size?: number): void;
        setBindGroup(index: number, group: GPUBindGroup, offsets?: number[] | Uint32Array): void;
        draw(vertexCount: number, instanceCount?: number, firstVertex?: number, firstInstance?: number): void;
        drawIndexed(indexCount: number, instanceCount?: number, firstIndex?: number, baseVertex?: number, firstInstance?: number): void;
    }
}
declare const document: MGFX.Document;
declare const GPUShaderStage: Record<"VERTEX" | "FRAGMENT" | "COMPUTE", number>;
declare const GPUMapMode: Record<"READ" | "WRITE", number>;
declare const GPUBufferUsage: Record<"MAP_READ" | "MAP_WRITE" | "COPY_SRC" | "COPY_DST" | "INDEX"
    | "VERTEX" | "UNIFORM" | "STORAGE" | "INDIRECT" | "QUERY_RESOLVE", number>;
declare const GPUTextureUsage: Record<"COPY_SRC" | "COPY_DST" | "TEXTURE_BINDING" | "STORAGE_BINDING" | "RENDER_ATTACHMENT", number>;
declare const GPUColorWrite: Record<"RED" | "GREEN" | "BLUE" | "ALPHA" | "ALL", number>;
type GPUCompilationMessageType = "error" | "warning" | "info";
interface GPUCompilationMessage {
    readonly message: string;
    readonly type: GPUCompilationMessageType;
    readonly lineNum: number;
    readonly linePos: number;
    readonly offset: number;
    readonly length: number;
}
interface GPUCompilationInfo { readonly messages: readonly GPUCompilationMessage[] }
interface GPUShaderModule extends MGFX.GPUHandle<"shaderModule"> {
    getCompilationInfo(): Promise<GPUCompilationInfo>;
}
type GPUTextureView = MGFX.GPUHandle<"textureView">;
type GPUBindGroupLayout = MGFX.GPUHandle<"bindGroupLayout">;
type GPUPipelineLayout = MGFX.GPUHandle<"pipelineLayout">;
type GPUBindGroup = MGFX.GPUHandle<"bindGroup">;
type GPUCommandBuffer = MGFX.GPUHandle<"commandBuffer">;
type GPURenderBundle = MGFX.GPUHandle<"renderBundle">;
interface GPUSampler { destroy(): void }
interface GPU {
    requestAdapter(options?: object): Promise<GPUAdapter>;
    getPreferredCanvasFormat(): string;
}
interface GPUAdapter {
    readonly features: Set<string>;
    readonly limits: Record<string, number>;
    requestDevice(descriptor?: {
        label?: string; requiredFeatures?: Iterable<string>; requiredLimits?: Record<string, number>;
        defaultQueue?: { label?: string };
    }): Promise<GPUDevice>;
}
interface GPUCanvasContext {
    readonly canvas: MGFX.Surface;
    configure(config: { device: GPUDevice; format: string; alphaMode?: string; usage?: number }): void;
    getCurrentTexture(): GPUTexture;
    getPreferredFormat(): string;
}
type GPUErrorFilter = "validation" | "out-of-memory" | "internal";
declare abstract class GPUError {
    readonly message: string;
    protected constructor(message: string);
}
declare class GPUValidationError extends GPUError { constructor(message: string) }
declare class GPUOutOfMemoryError extends GPUError { constructor(message: string) }
declare class GPUInternalError extends GPUError { constructor(message: string) }
interface GPUDevice {
    readonly queue: GPUQueue;
    readonly limits: Record<string, number>;
    readonly features: Set<string>;
    pushErrorScope(filter: GPUErrorFilter): void;
    popErrorScope(): Promise<GPUError | null>;
    createShaderModule(descriptor: { code: string; label?: string }): GPUShaderModule;
    createRenderPipeline(descriptor: MGFX.RenderPipeline): GPURenderPipeline;
    createRenderPipelineAsync(descriptor: MGFX.RenderPipeline): Promise<GPURenderPipeline>;
    createComputePipeline(descriptor: { layout?: GPUPipelineLayout | "auto"; compute: MGFX.ShaderStage; label?: string }): GPUComputePipeline;
    createTexture(descriptor: {
        size: MGFX.Extent; format: string; usage: number; dimension?: string;
        mipLevelCount?: number; sampleCount?: number; label?: string;
    }): GPUTexture | null;
    createTextureFromImage(path: string, options?: { format?: string }): GPUTexture | null;
    createBuffer(descriptor: { size: number; usage: number; mappedAtCreation?: boolean; label?: string }): GPUBuffer | null;
    createCommandEncoder(descriptor?: { label?: string }): GPUCommandEncoder;
    createRenderBundleEncoder(descriptor?: object): MGFX.RenderCommands & { finish(): GPURenderBundle };
    createBindGroupLayout(descriptor: { entries: object[]; label?: string }): GPUBindGroupLayout;
    createPipelineLayout(descriptor: { bindGroupLayouts: GPUBindGroupLayout[]; label?: string }): GPUPipelineLayout;
    createSampler(descriptor?: object): GPUSampler | null;
    createBindGroup(descriptor: { layout: GPUBindGroupLayout; label?: string; entries: {
        binding: number; resource: GPUTextureView | GPUSampler | { buffer: GPUBuffer; offset?: number; size?: number };
    }[] }): GPUBindGroup;
}
interface GPUBuffer {
    readonly size: number;
    readonly mapState: "mapped" | "unmapped" | "pending";
    mapAsync(mode: number, offset?: number, size?: number): Promise<void>;
    getMappedRange(offset?: number, size?: number): ArrayBuffer;
    unmap(): void;
    destroy(): void;
}
interface GPUTexture extends Readonly<MGFX.Size> {
    readonly format: string;
    createView(descriptor?: object): GPUTextureView;
    destroy(): void;
}
interface GPUQueue {
    submit(commands: GPUCommandBuffer[]): void;
    writeBuffer(buffer: GPUBuffer, offset: number, data: ArrayBuffer | ArrayBufferView, dataOffset?: number, size?: number): void;
    writeTexture(dest: MGFX.TextureCopy, data: ArrayBuffer | ArrayBufferView, layout: MGFX.DataLayout, size: MGFX.Extent): void;
    copyExternalImageToTexture(source: object, dest: MGFX.TextureCopy, size: MGFX.Extent): void;
}
interface GPURenderPassColorAttachment {
    view: GPUTextureView;
    depthSlice?: number;
    resolveTarget?: GPUTextureView;
    clearValue?: number[] | { r: number; g: number; b: number; a: number };
    loadOp?: "clear" | "load";
    storeOp?: "store" | "discard";
}
interface GPUCommandEncoder {
    beginRenderPass(descriptor: { colorAttachments: (GPURenderPassColorAttachment | null)[]; depthStencilAttachment?: object; label?: string }): GPURenderPassEncoder;
    beginComputePass(descriptor?: object): GPUComputePassEncoder;
    copyTextureToTexture(source: MGFX.TextureCopy, dest: MGFX.TextureCopy, size: MGFX.Extent): void;
    copyTextureToBuffer(source: MGFX.TextureCopy, dest: MGFX.DataLayout & { buffer: GPUBuffer }, size: MGFX.Extent): void;
    copyBufferToBuffer(source: GPUBuffer, sourceOffset: number, dest: GPUBuffer, destOffset: number, size: number): void;
    finish(): GPUCommandBuffer;
}
interface GPURenderPipeline extends MGFX.GPUHandle<"renderPipeline"> {
    getBindGroupLayout(index: number): GPUBindGroupLayout;
}
interface GPUComputePipeline extends MGFX.GPUHandle<"computePipeline"> {
    getBindGroupLayout(index: number): GPUBindGroupLayout;
}
interface GPURenderPassEncoder extends MGFX.RenderCommands {
    executeBundles(bundles: GPURenderBundle[]): void;
    setStencilReference(reference: number): void;
    setScissorRect(x: number, y: number, width: number, height: number): void;
    setViewport(x: number, y: number, width: number, height: number, minDepth?: number, maxDepth?: number): void;
    end(): void;
}
interface GPUComputePassEncoder {
    setPipeline(pipeline: GPUComputePipeline): void;
    setBindGroup(index: number, group: GPUBindGroup, offsets?: number[] | Uint32Array): void;
    dispatchWorkgroups(x: number, y?: number, z?: number): void;
    end(): void;
}
/** A static Gaussian cloud for a single-sample, color-only WebGPU pass. */
declare class GaussianSplatRenderer {
    /** PLY or .splat bytes, or 14 floats per splat (xyz, standard deviations, wxyz, RGBA). */
    constructor(data: ArrayBuffer | Float32Array, format?: string, sort?: "auto" | "cpu" | "gpu");
    readonly sortMode: "cpu" | "gpu" | undefined;
    readonly count: number;
    /** Column-major matrix, depth 0..1, viewport in pixels. Submit between views. */
    draw(pass: GPURenderPassEncoder, modelToClip: Float32Array, width: number, height: number,
         scale?: number, opacity?: number): void;
    destroy(): void;
}

declare function createOffscreen3DTexture(width: number, height: number, options?: {
    format?: string; sampleCount?: number; depth?: boolean;
}): Offscreen3DTexture | null;
interface Offscreen3DTexture extends Readonly<MGFX.Size> {
    readonly sampleCount: number;
    getColorView(): GPUTextureView | null;
    beginRenderPass(encoder: GPUCommandEncoder, options?: {
        clearColor?: number[]; loadOp?: "clear" | "load"; storeOp?: "store" | "discard";
    }): GPURenderPassEncoder | null;
    resize(width: number, height: number): boolean;
    updateImage(): boolean;
    draw(context: CanvasRenderingContext2D, ...args: MGFX.DrawArgs): void;
    destroy(): void;
}

// Data, local assets and HTTP (where a transport is available).
declare function atob(value: string): string;
declare function btoa(value: string): string;
declare class TextEncoder {
    readonly encoding: string;
    encode(input?: string): Uint8Array;
}
declare class TextDecoder {
    constructor(label?: string, options?: { fatal?: boolean; ignoreBOM?: boolean });
    readonly encoding: "utf-8";
    readonly ignoreBOM: boolean;
    readonly fatal: boolean;
    decode(input?: ArrayBuffer | ArrayBufferView): string;
}
declare class URL {
    constructor(url: string | URL, base?: string | URL);
    href: string;
    protocol: string;
    origin: string;
    pathname: string;
    search: string;
    hash: string;
    toString(): string;
    static createObjectURL(blob: Blob): string;
    static revokeObjectURL(id: string): void;
}
declare class Blob {
    constructor(parts?: MGFX.BodyPart[], options?: { type?: string });
    readonly type: string;
    readonly size: number;
    arrayBuffer(): Promise<ArrayBuffer>;
    bytes(): Promise<Uint8Array>;
    text(): Promise<string>;
    slice(start?: number, end?: number, type?: string): Blob;
}
interface ImageBitmap extends Readonly<MGFX.Size> { close(): void }
declare function createImageBitmap(source: Blob | Image | ImageBitmap, options?: { imageOrientation?: "flipY" | "none" }): Promise<ImageBitmap>;
declare namespace MGFX {
    type BodyPart = ArrayBuffer | ArrayBufferView | string | Blob;
    type HeadersInit = Headers | Record<string, string> | [string, string][];
    type AbortHandler = (event: { type: "abort"; target: AbortSignal }) => void;
    interface RequestOptions {
        method?: string; headers?: HeadersInit; signal?: AbortSignal;
        body?: BodyPart | null; credentials?: "omit" | "include" | "same-origin";
    }
    interface ResponseOptions { status?: number; statusText?: string; headers?: HeadersInit }
    interface Body {
        readonly headers: Headers;
        readonly bodyUsed: boolean;
        readonly body: ReadableStream | null;
        text(): Promise<string>;
        arrayBuffer(): Promise<ArrayBuffer>;
        bytes(): Promise<Uint8Array>;
        json(): Promise<unknown>;
        blob(): Promise<Blob>;
    }
    interface Window {
        fetch: typeof fetch;
        ResizeObserver: typeof ResizeObserver;
        AudioContext?: typeof AudioContext;
    }
}
declare class AbortSignal {
    static abort(reason?: unknown): AbortSignal;
    static any(signals: Iterable<AbortSignal>): AbortSignal;
    readonly aborted: boolean;
    readonly reason: unknown;
    onabort: MGFX.AbortHandler | null;
    addEventListener(type: "abort", callback: MGFX.AbortHandler): void;
    removeEventListener(type: "abort", callback: MGFX.AbortHandler): void;
    throwIfAborted(): void;
}
declare class AbortController {
    readonly signal: AbortSignal;
    abort(reason?: unknown): void;
}
declare class Headers {
    constructor(init?: MGFX.HeadersInit);
    set(name: string, value: string): void;
    append(name: string, value: string): void;
    get(name: string): string | null;
    has(name: string): boolean;
    delete(name: string): void;
    keys(): IterableIterator<string>;
    values(): IterableIterator<string>;
    entries(): IterableIterator<[string, string]>;
    [Symbol.iterator](): IterableIterator<[string, string]>;
    forEach(callback: (value: string, name: string, headers: Headers) => void, receiver?: unknown): void;
}
declare class ReadableStream {
    constructor(source?: {
        start?(controller: { enqueue(chunk: Uint8Array): void; close(): void; error(reason: unknown): void }): void;
        cancel?(reason: unknown): void;
    });
    readonly locked: boolean;
    getReader(): {
        read(): Promise<{ done: true } | { done: false; value: Uint8Array }>;
        cancel(reason?: unknown): Promise<void>;
        releaseLock(): void;
    };
}
interface Request extends MGFX.Body {}
declare class Request {
    constructor(input: string | URL | Request, options?: MGFX.RequestOptions);
    readonly url: string;
    readonly method: string;
    readonly signal: AbortSignal;
    readonly credentials: string;
    clone(): Request;
}
interface Response extends MGFX.Body {}
declare class Response {
    constructor(input?: MGFX.BodyPart | ReadableStream | null, options?: MGFX.ResponseOptions);
    static json(value: unknown, options?: MGFX.ResponseOptions): Response;
    readonly url: string;
    readonly ok: boolean;
    readonly status: number;
    readonly statusText: string;
    clone(): Response;
}
declare function fetch(input: string | URL | Request, options?: MGFX.RequestOptions): Promise<Response>;

declare namespace MGFX {
    interface Layout {
        width?: number | "grow" | "fit";
        height?: number | "grow" | "fit";
        padding?: number;
        childGap?: number;
        direction?: "row" | "column" | "leftToRight" | "topToBottom";
        alignX?: "left" | "center" | "right";
        alignY?: "top" | "center" | "bottom";
    }
    interface LayoutRect { color?: number[]; cornerRadius?: number }
    interface ClayAPI {
        init(width?: number, height?: number): this;
        setDimensions(width: number, height: number): this;
        setPointerState(x: number, y: number, pressed: boolean): this;
        beginLayout(): this;
        endLayout(): this;
        element(id: string, callback: () => void): this;
        element(id: string, layout: Layout, callback: () => void): this;
        element(id: string, layout: Layout, rect: LayoutRect, callback?: () => void): this;
        open(id: string, layout?: Layout, rect?: LayoutRect): this;
        open(id: string, index: number, layout?: Layout, rect?: LayoutRect): this;
        close(): this;
        text(content: string, config?: { color?: number[]; fontSize?: number }): this;
        isHovered(): boolean;
        setDebugEnabled(enabled: boolean): this;
    }
    interface BoxSize { inlineSize: number; blockSize: number }
    interface ResizeEntry {
        target: Surface;
        contentRect: Point & Rect & Size;
        contentBoxSize: BoxSize[];
        borderBoxSize: BoxSize[];
        devicePixelContentBoxSize: BoxSize[];
    }
}
declare const Clay: MGFX.ClayAPI;
declare class ResizeObserver {
    constructor(callback: (entries: MGFX.ResizeEntry[], observer: ResizeObserver) => void);
    observe(target: MGFX.Surface): void;
    unobserve(target: MGFX.Surface): void;
    disconnect(): void;
}
