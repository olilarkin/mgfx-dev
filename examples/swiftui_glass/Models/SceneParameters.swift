import SwiftUI

enum DemoScene: Int32, CaseIterable, Identifiable {
    case oscilloscope, shader, javascript, sponza, particles, chladni
    var id: Self { self }
    var title: String {
        switch self {
        case .oscilloscope: "Oscilloscope"
        case .shader: "Shader"
        case .javascript: "JavaScript"
        case .sponza: "Sponza"
        case .particles: "Particles"
        case .chladni: "Chladni"
        }
    }
}

enum ScopeAudioAction {
    case load(URL), play, pause, stop, seek(Float)
}

@MainActor @Observable
final class SceneParameters {
    var scene = DemoScene.javascript
    var chladni = MGFXChladniPresetSettings(0)
    var chladniPreset: Int32 = 0
    var chladniRevision = 0
    var chladniAction: Int32?
    var chladniFrequency: Float = 360
    var chladniAudioAvailable = true
    var particleSource = "function shape(i, count) {\n  const t = i / count * Math.PI * 2;\n  return {x: Math.cos(t), y: Math.sin(t), z: 0, r: 0.3, g: 0.8, b: 1};\n}"
    var particleSourceKind: Int32 = 0
    var restoreParticleShape = false
    var applyParticleSource = false
    var particleError = ""
    var particleShape: Int32 = 0
    var particleMorph = 0.05
    var particleSize = 0.012
    var particleFalloff = 2.0
    var particleThreshold = 0.2
    var particleIntensity = 1.5
    var particleBlur: Int32 = 4
    var resetParticleCamera = false
    var sponza = MGFXDeferredDefaultSettings()
    var sponzaMovement: Set<Int32> = []
    var resetSponzaCamera = false
    var scope = MGFXOscilloscopeDefaultSettings()
    var speed = 0.6
    var frequency = 4.0
    var hue = 0.55
    var paused = false
    var failure: String?
    var showFPS = false
    var fps = 0.0
    static var defaultScript: String {
        guard let url = Bundle.main.url(forResource: "ribbons", withExtension: "js", subdirectory: "scripts"),
              let code = try? String(contentsOf: url, encoding: .utf8) else {
            return "throw new Error('Could not load the bundled ribbons.js example.');"
        }
        return code
    }
    var scriptSource = SceneParameters.defaultScript
    var scriptRevision = 0
    var editorContentRevision = 0
    var editorReady = false
    var scriptDirty = false
    var liveScript = true
    var scriptError = ""
    var editorError = ""
    var shouldArm = false
    var scopeArmed = true
    var scopeTriggered = false
    var scopeHolding = false
    var audioFileName: String?
    var audioPlaying = false
    var audioPosition: Float = 0
    var audioDuration: Float = 0
    var audioError: String?
    var pendingAudioAction: ScopeAudioAction?

    var triggerStatus: String {
        if paused { return "Paused" }
        if !scope.triggerEnabled { return "Free running" }
        if scope.triggerMode == 2 && !scopeArmed { return "Captured" }
        if scopeHolding { return "Hold" }
        return scopeTriggered ? "Triggered" : "Waiting"
    }

    func reset() {
        if scene == .oscilloscope {
            scope = MGFXOscilloscopeDefaultSettings()
            shouldArm = true
        } else if scene == .chladni {
            chladniPreset = 0
            chladni = MGFXChladniPresetSettings(0)
            chladniRevision += 1
            chladniAction = 2
        } else if scene == .particles {
            restoreParticleShape = true
            particleError = ""
            particleShape = 0
            particleMorph = 0.05
            particleSize = 0.012
            particleFalloff = 2
            particleThreshold = 0.2
            particleIntensity = 1.5
            particleBlur = 4
            resetParticleCamera = true
        } else if scene == .sponza {
            sponza = MGFXDeferredDefaultSettings()
            resetSponzaCamera = true
        } else if scene == .javascript {
            scriptSource = Self.defaultScript
            scriptRevision += 1
            editorContentRevision += 1
            scriptDirty = false
        } else {
            speed = 0.6
            frequency = 4.0
            hue = 0.55
        }
        paused = false
    }
}
