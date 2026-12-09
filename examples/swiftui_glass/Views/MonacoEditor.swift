import SwiftUI

#if os(macOS)
import AppKit

struct MonacoEditor: NSViewRepresentable {
    let document: CodeDocument
    func makeCoordinator() -> Driver { Driver(document) }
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
        let document: CodeDocument
        var editor: MGFXCodeEditor?
        private var ready = false
        private var contentRevision = -1
        private var live: Bool?
        private var error: String?
        private var revision = -2

        init(_ document: CodeDocument) { self.document = document }

        func attach(_ view: NSView) {
            guard editor == nil, let resources = Bundle.main.resourceURL else { return }
            let root = resources.appendingPathComponent("editor")
            guard FileManager.default.fileExists(atPath: root.appendingPathComponent("editor.html").path),
                  FileManager.default.fileExists(atPath: root.appendingPathComponent("monaco/vs/loader.js").path) else {
                document.editorError = "The bundled Monaco resources are missing. Rebuild the app."
                return
            }
            editor = MGFXCodeEditor(view: Unmanaged.passUnretained(view).toOpaque(),
                                    root: root.path,
                                    width: Float(view.bounds.width), height: Float(view.bounds.height))
            guard let editor else {
                document.editorError = "Could not open the native editor webview."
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
                document.ready = true
                document.editorError = ""
                synchronize()
            case "dirty":
                document.dirty = object["dirty"] as? Bool ?? true
                if let text = object["text"] as? String { document.source = text }
            case "save":
                if let text = object["text"] as? String {
                    document.source = text
                    document.apply()
                }
            case "editorError": document.editorError = object["message"] as? String ?? "Monaco could not load."
            default: break
            }
        }

        func synchronize() {
            guard ready, let editor else { return }
            if contentRevision != document.contentRevision {
                contentRevision = document.contentRevision
                editor.setSource(document.source, path: document.path)
            }
            if live != document.live {
                live = document.live
                editor.setAutoApply(document.live)
            }
            if document.appliedRevision == document.revision,
               error != document.error || revision != document.appliedRevision {
                error = document.error
                revision = document.appliedRevision
                editor.setRuntimeError(document.error, appliedSource: document.submittedSource)
            }
        }

        func stop() {
            editor?.messageHandler = nil
            editor = nil
            document.ready = false
        }
    }
}
#else
// MGFX's native WebView backend is currently macOS-only.
struct MonacoEditor: View {
    let document: CodeDocument
    var body: some View {
        ContentUnavailableView("Monaco editor requires macOS", systemImage: "macwindow")
    }
}
#endif
