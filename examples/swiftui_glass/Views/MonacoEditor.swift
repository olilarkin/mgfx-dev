import SwiftUI

#if os(macOS)
import AppKit

struct MonacoEditor: NSViewRepresentable {
    let parameters: SceneParameters
    func makeCoordinator() -> Driver { Driver(parameters) }
    func makeNSView(context: Context) -> HostView {
        let view = HostView(frame: NSRect(x: 0, y: 0, width: 580, height: 480))
        view.driver = context.coordinator
        return view
    }
    func updateNSView(_ view: HostView, context: Context) { context.coordinator.synchronize() }
    static func dismantleNSView(_ view: HostView, coordinator: Driver) { coordinator.stop() }

    final class HostView: NSView {
        weak var driver: Driver?
        override func viewDidMoveToWindow() {
            super.viewDidMoveToWindow()
            if window != nil { driver?.attach(self) }
        }
        override func layout() {
            super.layout()
            driver?.editor?.resizeWidth(Float(bounds.width), height: Float(bounds.height))
        }
    }

    @MainActor
    final class Driver {
        let parameters: SceneParameters
        var editor: MGFXCodeEditor?
        private var ready = false
        private var contentRevision = -1
        private var live: Bool?
        private var error: String?
        private var revision = -1

        init(_ parameters: SceneParameters) { self.parameters = parameters }

        func attach(_ view: NSView) {
            guard editor == nil, let resources = Bundle.main.resourceURL else { return }
            let root = resources.appendingPathComponent("editor")
            guard FileManager.default.fileExists(atPath: root.appendingPathComponent("editor.html").path),
                  FileManager.default.fileExists(atPath: root.appendingPathComponent("monaco/vs/loader.js").path) else {
                parameters.editorError = "The bundled Monaco resources are missing. Rebuild the app."
                return
            }
            editor = MGFXCodeEditor(view: Unmanaged.passUnretained(view).toOpaque(),
                                    root: root.path,
                                    width: Float(view.bounds.width), height: Float(view.bounds.height))
            guard let editor else {
                parameters.editorError = "Could not open the native editor webview."
                return
            }
            editor.messageHandler = { [weak self] message in
                MainActor.assumeIsolated { self?.receive(message) }
            }
        }

        private func receive(_ message: String) {
            guard let data = message.data(using: .utf8),
                  let object = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
                  let type = object["type"] as? String else { return }
            switch type {
            case "ready":
                ready = true
                parameters.editorReady = true
                parameters.editorError = ""
                synchronize()
            case "dirty":
                parameters.scriptDirty = object["dirty"] as? Bool ?? true
                if let text = object["text"] as? String { parameters.scriptSource = text }
            case "save":
                if let text = object["text"] as? String {
                    parameters.scriptSource = text
                    parameters.scriptRevision += 1
                }
            case "editorError": parameters.editorError = object["message"] as? String ?? "Monaco could not load."
            default: break
            }
        }

        func synchronize() {
            guard ready, let editor else { return }
            if contentRevision != parameters.editorContentRevision {
                contentRevision = parameters.editorContentRevision
                editor.setSource(parameters.scriptSource)
            }
            if live != parameters.liveScript {
                live = parameters.liveScript
                editor.setAutoApply(parameters.liveScript)
            }
            if error != parameters.scriptError || revision != parameters.scriptRevision {
                error = parameters.scriptError
                revision = parameters.scriptRevision
                editor.setRuntimeError(parameters.scriptError)
            }
        }

        func stop() {
            editor?.messageHandler = nil
            editor = nil
            parameters.editorReady = false
        }
    }
}
#else
// MGFX's native WebView backend is currently macOS-only.
struct MonacoEditor: View {
    let parameters: SceneParameters
    var body: some View {
        ContentUnavailableView("Monaco editor requires macOS", systemImage: "macwindow")
    }
}
#endif
