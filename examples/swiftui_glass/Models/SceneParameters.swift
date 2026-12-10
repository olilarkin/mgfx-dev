import SwiftUI

enum DemoScene: Int32, CaseIterable, Identifiable {
    case oscilloscope, shader, javascript, sponza, particles, chladni, paragraph, stringSynth
    var id: Self { self }
    var title: String {
        switch self {
        case .oscilloscope: "Oscilloscope"
        case .shader: "Shader"
        case .javascript: "JavaScript"
        case .sponza: "Sponza"
        case .particles: "Particles"
        case .chladni: "Chladni"
        case .paragraph: "SkParagraph"
        case .stringSynth: "String Synth"
        }
    }
}

enum ScopeAudioAction {
    case load(URL), play, pause, stop, seek(Float)
}

@MainActor @Observable
final class SceneParameters {
    var scene = DemoScene.javascript
    var paragraphPage: Int32 = 0
    var paragraphScroll = 0.0
    static let paragraphPages = ["Basic Styling", "Font Families", "Text Alignment",
                                 "Decorations", "Truncation", "Emoji"]
    var chladni = MGFXChladniPresetSettings(0)
    var chladniPreset: Int32 = 0
    var chladniRevision = 0
    var chladniAction: Int32?
    var chladniFrequency: Float = 360
    var chladniAudioAvailable = true
    var synth = MGFXSynthDefaultSettings()
    var synthRevision = 0
    var synthChords: [String] = []
    var synthStrum = false
    var synthAudioAvailable = true
    var synthComputeTime: Float = 0
    var synthBufferUsage: Float = 0
    var synthUnderruns: UInt64 = 0
    var synthVoices: Int32 = 0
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
    var paused = false
    var failure: String?
    var showFPS = false
    var fps = 0.0
    static var defaultScript: String {
        guard let url = Bundle.main.url(forResource: "bouncing_square", withExtension: "js", subdirectory: "scripts"),
              let code = try? String(contentsOf: url, encoding: .utf8) else {
            return "throw new Error('Could not load the bundled bouncing_square.js example.');"
        }
        return code
    }
    let script = CodeDocument(path: "bouncing_square.js", source: SceneParameters.defaultScript)
    var shaderPreset = ShaderPreset.flow
    private let shaderDocuments = Dictionary(uniqueKeysWithValues: ShaderPreset.allCases.map {
        ($0, ShaderDocument(path: "\($0.rawValue).sksl", source: $0.source))
    })
    var shaderState: ShaderDocument { shaderDocuments[shaderPreset]! }
    var shader: CodeDocument { shaderState.code }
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
        } else if scene == .paragraph {
            paragraphPage = 0
            paragraphScroll = 0
        } else if scene == .stringSynth {
            synth = MGFXSynthDefaultSettings()
            synthRevision += 1
            synthStrum = false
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
            script.reset(to: Self.defaultScript)
        } else {
            shaderState.reset(to: shaderPreset.source)
            speed = 0.6
        }
        paused = false
    }
}
