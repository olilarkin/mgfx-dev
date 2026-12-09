import SwiftUI
#if os(macOS)
import AppKit
#else
import UIKit
#endif

// SwiftUI owns the model; the coordinator owns the native renderer and timer.
// A single main-thread loop makes parameter edits and teardown race-free.
@MainActor
final class SurfaceDriver {
    var renderer: MGFXRenderer?
    var parameters: SceneParameters
    var active = true {
        didSet { if !active { renderer?.setScopeSuspended(true) } }
    }
    private var timer: Timer?
    private var sampleStart = ProcessInfo.processInfo.systemUptime
    private var sampleFrames = 0
    private var statusTime = 0.0
    private var lastSize = CGSize.zero
    private var lastPixels = CGSize.zero
    private var previousScene: DemoScene?
    private var scriptRevision = -1

    init(_ parameters: SceneParameters) { self.parameters = parameters }

    func attach(_ view: UnsafeMutableRawPointer, size: CGSize) {
        renderer = MGFXRenderer(view: view, width: Int32(max(1, size.width)), height: Int32(max(1, size.height)))
        if renderer == nil {
            parameters.failure = "MGFX could not create the GPU context. Check the console for details."
        } else if let failure = renderer?.failure, !failure.isEmpty {
            parameters.failure = failure
        }
        let timer = Timer(timeInterval: 1.0 / 60, repeats: true) { [weak self] _ in
            MainActor.assumeIsolated { self?.draw() }
        }
        self.timer = timer
        RunLoop.main.add(timer, forMode: .common)
    }

    func resize(_ size: CGSize, pixels: CGSize) {
        guard size.width > 0, size.height > 0 else { return }
        guard size != lastSize || pixels != lastPixels else { return }
        lastSize = size
        lastPixels = pixels
        renderer?.resizeWidth(Int32(size.width), height: Int32(size.height),
                              pixelWidth: Int32(pixels.width), pixelHeight: Int32(pixels.height))
    }

    private func draw() {
        guard active, renderer != nil else {
            sampleStart = ProcessInfo.processInfo.systemUptime
            sampleFrames = 0
            return
        }
        if previousScene != parameters.scene {
            // Each scene owns its GPU resources and audio lifetime. Re-selecting
            // the scope keeps its settings but starts with an empty file player.
            if previousScene != nil {
                parameters.audioFileName = nil
                parameters.audioPlaying = false
                parameters.audioDuration = 0
                parameters.audioPosition = 0
            }
            previousScene = parameters.scene
            scriptRevision = -1
        }
        if parameters.scene == .javascript && scriptRevision != parameters.scriptRevision {
            scriptRevision = parameters.scriptRevision
            if renderer?.loadJavaScript(parameters.scriptSource) == true {
                parameters.scriptDirty = false
            }
            parameters.scriptError = renderer?.javaScriptError ?? "Could not create the JavaScript scene."
        }
        if parameters.scene == .oscilloscope {
            if let action = parameters.pendingAudioAction {
                parameters.pendingAudioAction = nil
                perform(action)
            }
        }
        renderer?.drawScene(parameters.scene.rawValue, settings: parameters.scope,
                            speed: parameters.speed, frequency: parameters.frequency,
                            hue: parameters.hue, paused: parameters.paused)
        if parameters.shouldArm {
            renderer?.armScope()
            parameters.shouldArm = false
        }
        let now = ProcessInfo.processInfo.systemUptime
        if now - statusTime >= 0.25, let renderer {
            statusTime = now
            if parameters.scene == .javascript { parameters.scriptError = renderer.javaScriptError }
            parameters.scopeArmed = renderer.scopeArmed
            parameters.scopeTriggered = renderer.scopeTriggered
            parameters.scopeHolding = renderer.scopeHolding
            parameters.audioPlaying = renderer.audioPlaying
            parameters.audioPosition = renderer.audioPosition
            parameters.audioDuration = renderer.audioDuration
            if parameters.scope.audioOutputEnabled && !parameters.paused &&
                parameters.scene == .oscilloscope && parameters.scope.signalSource != 7 && !renderer.generatorAudible {
                parameters.scope.audioOutputEnabled = false
                parameters.audioError = "Could not open the audio output device."
            }
        }
        guard parameters.showFPS else {
            sampleStart = now
            sampleFrames = 0
            return
        }
        sampleFrames += 1
        let elapsed = now - sampleStart
        if elapsed >= 0.5 {
            parameters.fps = Double(sampleFrames) / elapsed
            sampleStart = now
            sampleFrames = 0
        }
    }

    private func perform(_ action: ScopeAudioAction) {
        guard let renderer else { return }
        switch action {
        case .load(let url):
            let scoped = url.startAccessingSecurityScopedResource()
            defer { if scoped { url.stopAccessingSecurityScopedResource() } }
            if renderer.loadAudioPath(url.path) {
                parameters.audioFileName = url.lastPathComponent
                parameters.audioError = nil
                parameters.scope.signalSource = 7
                parameters.paused = false
            } else {
                parameters.audioFileName = nil
                parameters.audioError = "Could not decode this audio file. Try WAV, MP3, OGG, or FLAC."
            }
        case .play:
            parameters.paused = false
            renderer.audioCommand(0, position: 0)
        case .pause: renderer.audioCommand(1, position: 0)
        case .stop: renderer.audioCommand(2, position: 0)
        case .seek(let position): renderer.audioCommand(3, position: position)
        }
    }

    func stop() {
        timer?.invalidate()
        timer = nil
        renderer = nil
    }
}

#if os(macOS)
struct MGFXSurface: NSViewRepresentable {
    let parameters: SceneParameters
    let active: Bool
    func makeCoordinator() -> SurfaceDriver { SurfaceDriver(parameters) }
    func makeNSView(context: Context) -> HostView {
        let view = HostView(frame: NSRect(x: 0, y: 0, width: 800, height: 600))
        view.driver = context.coordinator
        return view
    }
    func updateNSView(_ view: HostView, context: Context) { context.coordinator.active = active }
    static func dismantleNSView(_ view: HostView, coordinator: SurfaceDriver) { coordinator.stop() }

    final class HostView: NSView {
        weak var driver: SurfaceDriver?
        override func viewDidMoveToWindow() {
            super.viewDidMoveToWindow()
            guard window != nil, let driver, driver.renderer == nil else { return }
            driver.attach(Unmanaged.passUnretained(self).toOpaque(), size: bounds.size)
            resizeRenderer()
        }
        override func layout() { super.layout(); resizeRenderer() }
        override func setFrameSize(_ newSize: NSSize) {
            super.setFrameSize(newSize)
            resizeRenderer()
        }
        override func viewDidChangeBackingProperties() { super.viewDidChangeBackingProperties(); resizeRenderer() }
        private func resizeRenderer() {
            // Embedded SDL windows are external: setSizePixels resizes the GPU
            // drawable, but the host must also lay out SDL's native child view.
            for child in subviews {
                child.autoresizingMask = [.width, .height]
                if child.frame != bounds { child.frame = bounds }
            }
            driver?.resize(bounds.size, pixels: convertToBacking(bounds).size)
        }
    }
}
#else
struct MGFXSurface: UIViewRepresentable {
    let parameters: SceneParameters
    let active: Bool
    func makeCoordinator() -> SurfaceDriver { SurfaceDriver(parameters) }
    func makeUIView(context: Context) -> HostView {
        let view = HostView(frame: CGRect(x: 0, y: 0, width: 800, height: 600))
        view.driver = context.coordinator
        return view
    }
    func updateUIView(_ view: HostView, context: Context) { context.coordinator.active = active }
    static func dismantleUIView(_ view: HostView, coordinator: SurfaceDriver) { coordinator.stop() }

    final class HostView: UIView {
        weak var driver: SurfaceDriver?
        override func didMoveToWindow() {
            super.didMoveToWindow()
            guard window != nil, let driver, driver.renderer == nil else { return }
            driver.attach(Unmanaged.passUnretained(self).toOpaque(), size: bounds.size)
            setNeedsLayout()
        }
        override func layoutSubviews() {
            super.layoutSubviews()
            for child in subviews {
                child.autoresizingMask = [.flexibleWidth, .flexibleHeight]
                if child.frame != bounds { child.frame = bounds }
            }
            let scale = window?.screen.scale ?? contentScaleFactor
            driver?.resize(bounds.size, pixels: CGSize(width: bounds.width * scale, height: bounds.height * scale))
        }
    }
}
#endif
