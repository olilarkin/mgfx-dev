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
    var controlsVisible = true
    var active = true {
        didSet {
            if !active {
                renderer?.setScopeSuspended(true)
                renderer?.setChladniSuspended(true)
                renderer?.setSynthSuspended(true)
                renderer?.clearSponzaInput()
                parameters.sponzaMovement.removeAll()
            }
        }
    }
    private var timer: Timer?
    private var sampleStart = ProcessInfo.processInfo.systemUptime
    private var sampleFrames = 0
    private var statusTime = 0.0
    private var lastSize = CGSize.zero
    private var lastPixels = CGSize.zero
    private var previousScene: DemoScene?
    private var chladniRevision = -1
    private var synthRevision = -1
    private var scriptRevision = -1
    private var shaderRevision = -1
    private var shaderDocument: ShaderDocument?
    private var shaderUniformSnapshot: [ShaderUniform]?
    private var publishedSponzaTime: Float?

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
            chladniRevision = -1
            synthRevision = -1
            publishedSponzaTime = nil
            parameters.sponzaMovement.removeAll()
        }
        if parameters.scene == .javascript && scriptRevision != parameters.script.revision {
            scriptRevision = parameters.script.revision
            if renderer?.loadJavaScript(parameters.script.submittedSource) == true {
                parameters.script.dirty = parameters.script.source != parameters.script.submittedSource
            }
            parameters.script.error = renderer?.javaScriptError ?? "Could not create the JavaScript scene."
            parameters.script.appliedRevision = scriptRevision
        }
        if parameters.scene == .shader && (shaderDocument !== parameters.shaderState || shaderRevision != parameters.shader.revision) {
            let state = parameters.shaderState
            // Restore this preset's last good effect before trying a draft that
            // may have failed earlier. Its controls must match the visible effect.
            if shaderDocument !== state, let source = state.lastGoodSource,
               renderer?.loadShader(source).isEmpty == true {
                state.accept(renderer?.shaderUniforms ?? [], source: source)
            }
            shaderDocument = state
            shaderRevision = parameters.shader.revision
            parameters.shader.error = renderer?.loadShader(parameters.shader.submittedSource) ?? "Renderer unavailable"
            parameters.shader.appliedRevision = shaderRevision
            if parameters.shader.error.isEmpty {
                state.accept(renderer?.shaderUniforms ?? [], source: parameters.shader.submittedSource)
                parameters.shader.dirty = parameters.shader.source != parameters.shader.submittedSource
            }
            shaderUniformSnapshot = nil
        }
        if parameters.scene == .shader, shaderUniformSnapshot != parameters.shaderState.uniforms {
            for uniform in parameters.shaderState.uniforms {
                renderer?.setShaderUniform(uniform.name, values: uniform.values.map { NSNumber(value: $0) })
            }
            shaderUniformSnapshot = parameters.shaderState.uniforms
        }
        if parameters.scene == .oscilloscope {
            if let action = parameters.pendingAudioAction {
                parameters.pendingAudioAction = nil
                perform(action)
            }
        }
        if parameters.scene == .sponza, let renderer {
            var settings = parameters.sponza
            // Feed animated time back without treating our own status updates
            // as edits to the day/night slider.
            if publishedSponzaTime == settings.timeOfDay { settings.timeOfDay = renderer.sponzaTimeOfDay }
            renderer.setSponzaSettings(settings, resetCamera: parameters.resetSponzaCamera)
            parameters.resetSponzaCamera = false
            for direction: Int32 in 0..<6 {
                renderer.sponzaMove(direction, pressed: !parameters.paused && parameters.sponzaMovement.contains(direction))
            }
        }
        if parameters.scene == .stringSynth {
            if synthRevision != parameters.synthRevision {
                renderer?.setSynthSettings(parameters.synth)
                synthRevision = parameters.synthRevision
                parameters.synthChords = renderer?.synthChords ?? []
            }
            renderer?.setSynthSuspended(parameters.paused)
            renderer?.setSynthControlsVisible(controlsVisible)
            if parameters.synthStrum {
                renderer?.strumSynth()
                parameters.synthStrum = false
            }
        }
        if parameters.scene == .chladni {
            if chladniRevision != parameters.chladniRevision {
                renderer?.setChladniSettings(parameters.chladni)
                chladniRevision = parameters.chladniRevision
            }
            renderer?.setChladniSuspended(parameters.paused)
            renderer?.setChladniControlsVisible(controlsVisible)
            if let action = parameters.chladniAction {
                renderer?.chladniAction(action)
                parameters.chladniAction = nil
            }
        }
        if parameters.scene == .particles {
            renderer?.setParticleShape(parameters.particleShape, morph: Float(parameters.particleMorph),
                                       size: Float(parameters.particleSize), falloff: Float(parameters.particleFalloff),
                                       threshold: Float(parameters.particleThreshold), intensity: Float(parameters.particleIntensity),
                                       blur: parameters.particleBlur, resetCamera: parameters.resetParticleCamera)
            parameters.resetParticleCamera = false
            if parameters.restoreParticleShape {
                renderer?.restoreParticleShape(parameters.particleShape)
                parameters.restoreParticleShape = false
            }
            if parameters.applyParticleSource {
                parameters.applyParticleSource = false
                parameters.particleError = renderer?.applyParticleSource(parameters.particleSource, kind: parameters.particleSourceKind) ?? "Renderer unavailable"
            }
        }
        if parameters.scene == .paragraph {
            renderer?.setParagraphPage(parameters.paragraphPage, scroll: Float(parameters.paragraphScroll))
        }
        renderer?.drawScene(parameters.scene.rawValue, settings: parameters.scope,
                            speed: parameters.speed, paused: parameters.paused)
        if parameters.scene == .chladni, let renderer {
            if parameters.chladniFrequency != renderer.chladniFrequency {
                parameters.chladniFrequency = renderer.chladniFrequency
                parameters.chladni.frequency = renderer.chladniFrequency
            }
            if parameters.chladni.tour != renderer.chladniTour { parameters.chladni.tour = renderer.chladniTour }
            if parameters.chladni.drive != renderer.chladniDrive { parameters.chladni.drive = renderer.chladniDrive }
            if parameters.chladniAudioAvailable != renderer.chladniAudioAvailable {
                parameters.chladniAudioAvailable = renderer.chladniAudioAvailable
            }
        }
        if let failure = renderer?.failure { parameters.failure = failure.isEmpty ? nil : failure }
        if parameters.scene == .stringSynth, let renderer, parameters.synth.chord != renderer.synthChord {
            parameters.synth.chord = renderer.synthChord
        }
        if parameters.shouldArm {
            renderer?.armScope()
            parameters.shouldArm = false
        }
        let now = ProcessInfo.processInfo.systemUptime
        if now - statusTime >= 0.25, let renderer {
            statusTime = now
            if parameters.scene == .javascript { parameters.script.error = renderer.javaScriptError }
            if parameters.scene == .sponza {
                parameters.sponza.timeOfDay = renderer.sponzaTimeOfDay
                publishedSponzaTime = parameters.sponza.timeOfDay
            }
            if parameters.scene == .stringSynth {
                parameters.synthAudioAvailable = renderer.synthAudioAvailable
                parameters.synthComputeTime = renderer.synthComputeTime
                parameters.synthBufferUsage = renderer.synthBufferUsage
                parameters.synthUnderruns = renderer.synthUnderruns
                parameters.synthVoices = renderer.synthVoices
            }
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
    let controlsVisible: Bool
    func makeCoordinator() -> SurfaceDriver { SurfaceDriver(parameters) }
    func makeNSView(context: Context) -> HostView {
        let view = HostView(frame: NSRect(x: 0, y: 0, width: 800, height: 600))
        view.driver = context.coordinator
        return view
    }
    func updateNSView(_ view: HostView, context: Context) {
        context.coordinator.active = active
        context.coordinator.controlsVisible = controlsVisible
    }
    static func dismantleNSView(_ view: HostView, coordinator: SurfaceDriver) { coordinator.stop() }

    final class HostView: NSView {
        weak var driver: SurfaceDriver?
        override func viewDidMoveToWindow() {
            super.viewDidMoveToWindow()
            guard window != nil, let driver, driver.renderer == nil else { return }
            driver.attach(Unmanaged.passUnretained(self).toOpaque(), size: bounds.size)
            resizeRenderer()
        }
        override var acceptsFirstResponder: Bool {
            driver?.parameters.scene == .sponza || driver?.parameters.scene == .paragraph
        }
        override func hitTest(_ point: NSPoint) -> NSView? {
            let hit = super.hitTest(point)
            return hit != nil && (driver?.parameters.scene == .sponza || driver?.parameters.scene == .particles || driver?.parameters.scene == .chladni || driver?.parameters.scene == .paragraph || driver?.parameters.scene == .stringSynth) ? self : hit
        }
        private func chladniPointer(_ event: NSEvent, phase: Int32, right: Bool = false) {
            let p = convert(event.locationInWindow, from: nil)
            driver?.renderer?.chladniPointer(phase, x: Float(p.x), y: Float(bounds.height - p.y), driver: right)
        }
        private func synthPointer(_ event: NSEvent, phase: Int32) {
            let p = convert(event.locationInWindow, from: nil)
            driver?.renderer?.synthPointer(phase, x: Float(p.x), y: Float(bounds.height - p.y))
        }
        override func mouseDown(with event: NSEvent) {
            window?.makeFirstResponder(self)
            if driver?.parameters.scene == .chladni { chladniPointer(event, phase: 0) }
            if driver?.parameters.scene == .stringSynth { synthPointer(event, phase: 0) }
        }
        override func mouseUp(with event: NSEvent) {
            if driver?.parameters.scene == .chladni { chladniPointer(event, phase: 2) }
            if driver?.parameters.scene == .stringSynth { synthPointer(event, phase: 2) }
        }
        override func rightMouseUp(with event: NSEvent) { mouseUp(with: event) }
        override func mouseDragged(with event: NSEvent) {
            if driver?.parameters.scene == .stringSynth { synthPointer(event, phase: 1); return }
            if driver?.parameters.scene == .chladni { chladniPointer(event, phase: 1); return }
            if driver?.parameters.scene == .particles {
                driver?.renderer?.particleLookX(Float(event.deltaX), y: Float(event.deltaY))
            } else { driver?.renderer?.sponzaLookX(Float(event.deltaX), y: Float(event.deltaY)) }
        }
        override func rightMouseDown(with event: NSEvent) {
            window?.makeFirstResponder(self)
            if driver?.parameters.scene == .chladni { chladniPointer(event, phase: 0, right: true) }
        }
        override func rightMouseDragged(with event: NSEvent) { mouseDragged(with: event) }
        override func scrollWheel(with event: NSEvent) {
            if driver?.parameters.scene == .paragraph, let driver {
                let range = max(1, driver.renderer?.paragraphScrollRange ?? 1)
                driver.parameters.paragraphScroll = min(1, max(0, driver.parameters.paragraphScroll - Double(Float(event.scrollingDeltaY) / range)))
                return
            }
            let amount = Float(event.scrollingDeltaY) * (event.hasPreciseScrollingDeltas ? 0.1 : 1)
            if driver?.parameters.scene == .particles { driver?.renderer?.particleZoom(amount) }
            else { driver?.renderer?.sponzaZoom(amount) }
        }
        override func magnify(with event: NSEvent) {
            if driver?.parameters.scene == .particles { driver?.renderer?.particleZoom(Float(event.magnification) * 10) }
            else { driver?.renderer?.sponzaZoom(Float(event.magnification) * 10) }
        }
        private func direction(for event: NSEvent) -> Int32? {
            switch event.keyCode {
            case 13, 126: 0 // W / up
            case 1, 125: 1 // S / down
            case 0, 123: 2 // A / left
            case 2, 124: 3 // D / right
            case 14: 4 // E
            case 12: 5 // Q
            default: nil
            }
        }
        override func keyDown(with event: NSEvent) {
            if driver?.parameters.scene == .paragraph, let driver,
               !event.modifierFlags.contains(.command), event.keyCode == 123 || event.keyCode == 124 {
                driver.parameters.paragraphPage = (driver.parameters.paragraphPage + (event.keyCode == 123 ? 5 : 1)) % 6
                driver.parameters.paragraphScroll = 0
                return
            }
            if let direction = direction(for: event), !event.modifierFlags.contains(.command) {
                driver?.parameters.sponzaMovement.insert(direction)
            } else { super.keyDown(with: event) }
        }
        override func keyUp(with event: NSEvent) {
            if let direction = direction(for: event) { driver?.parameters.sponzaMovement.remove(direction) }
            else { super.keyUp(with: event) }
        }
        override func resignFirstResponder() -> Bool {
            driver?.renderer?.synthPointer(3, x: 0, y: 0)
            driver?.parameters.sponzaMovement.removeAll()
            driver?.renderer?.clearSponzaInput()
            return super.resignFirstResponder()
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
    let controlsVisible: Bool
    func makeCoordinator() -> SurfaceDriver { SurfaceDriver(parameters) }
    func makeUIView(context: Context) -> HostView {
        let view = HostView(frame: CGRect(x: 0, y: 0, width: 800, height: 600))
        view.driver = context.coordinator
        return view
    }
    func updateUIView(_ view: HostView, context: Context) {
        context.coordinator.active = active
        context.coordinator.controlsVisible = controlsVisible
    }
    static func dismantleUIView(_ view: HostView, coordinator: SurfaceDriver) { coordinator.stop() }

    final class HostView: UIView {
        weak var driver: SurfaceDriver?
        override func didMoveToWindow() {
            super.didMoveToWindow()
            guard window != nil, let driver, driver.renderer == nil else { return }
            driver.attach(Unmanaged.passUnretained(self).toOpaque(), size: bounds.size)
            setNeedsLayout()
        }
        private var previousPan = CGPoint.zero
        override init(frame: CGRect) {
            super.init(frame: frame)
            addGestureRecognizer(UITapGestureRecognizer(target: self, action: #selector(tap(_:))))
            addGestureRecognizer(UIPanGestureRecognizer(target: self, action: #selector(pan(_:))))
            addGestureRecognizer(UIPinchGestureRecognizer(target: self, action: #selector(pinch(_:))))
        }
        required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }
        @objc private func tap(_ gesture: UITapGestureRecognizer) {
            if driver?.parameters.scene == .stringSynth {
                let p = gesture.location(in: self)
                driver?.renderer?.synthPointer(0, x: Float(p.x), y: Float(p.y))
                driver?.renderer?.synthPointer(2, x: Float(p.x), y: Float(p.y))
                return
            }
            guard driver?.parameters.scene == .chladni else { return }
            let p = gesture.location(in: self)
            driver?.renderer?.chladniPointer(0, x: Float(p.x), y: Float(p.y), driver: false)
            driver?.renderer?.chladniPointer(2, x: Float(p.x), y: Float(p.y), driver: false)
        }
        @objc private func pan(_ gesture: UIPanGestureRecognizer) {
            if driver?.parameters.scene == .stringSynth {
                let p = gesture.location(in: self)
                let phase: Int32 = gesture.state == .cancelled || gesture.state == .failed ? 3 :
                    (gesture.state == .began ? 0 : (gesture.state == .changed ? 1 : 2))
                driver?.renderer?.synthPointer(phase, x: Float(p.x), y: Float(p.y))
                return
            }
            if driver?.parameters.scene == .paragraph, let driver {
                let movement = gesture.translation(in: self)
                let range = max(1, driver.renderer?.paragraphScrollRange ?? 1)
                driver.parameters.paragraphScroll = min(1, max(0, driver.parameters.paragraphScroll - Double(Float(movement.y) / range)))
                gesture.setTranslation(.zero, in: self)
                return
            }
            if driver?.parameters.scene == .chladni {
                let p = gesture.location(in: self)
                let phase: Int32 = gesture.state == .began ? 0 : (gesture.state == .changed ? 1 : 2)
                driver?.renderer?.chladniPointer(phase, x: Float(p.x), y: Float(p.y), driver: false)
                return
            }
            guard driver?.parameters.scene == .sponza || driver?.parameters.scene == .particles else { return }
            let position = gesture.translation(in: self)
            if gesture.state == .began { previousPan = .zero }
            if driver?.parameters.scene == .particles {
                driver?.renderer?.particleLookX(Float(position.x - previousPan.x), y: Float(position.y - previousPan.y))
            } else { driver?.renderer?.sponzaLookX(Float(position.x - previousPan.x), y: Float(position.y - previousPan.y)) }
            previousPan = position
        }
        @objc private func pinch(_ gesture: UIPinchGestureRecognizer) {
            guard driver?.parameters.scene == .sponza || driver?.parameters.scene == .particles else { return }
            if driver?.parameters.scene == .particles { driver?.renderer?.particleZoom(Float(gesture.scale - 1) * 10) }
            else { driver?.renderer?.sponzaZoom(Float(gesture.scale - 1) * 10) }
            gesture.scale = 1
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
