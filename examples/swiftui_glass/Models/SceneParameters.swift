import SwiftUI

enum DemoScene: Int32, CaseIterable, Identifiable {
    case oscilloscope, shader, javascript
    var id: Self { self }
    var title: String {
        switch self {
        case .oscilloscope: "Oscilloscope"
        case .shader: "Shader"
        case .javascript: "JavaScript"
        }
    }
}

enum ScopeAudioAction {
    case load(URL), play, pause, stop, seek(Float)
}

@MainActor @Observable
final class SceneParameters {
    var scene = DemoScene.javascript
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
