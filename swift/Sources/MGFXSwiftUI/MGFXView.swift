import MGFXBridge
import QuartzCore
import SwiftUI

/// A native MGFX canvas for a JavaScript module or an inline script.
///
/// Changing the script starts a new context. To reload the same file from
/// disk, change the view's identity with `.id(revision)`.
public struct MGFXView: View {
    private let script: Script
    private let isPaused: Bool
    private let onError: (String) -> Void

    /// Loads an ES module. Keep any required security-scoped access active
    /// for the lifetime of the view, including access to relative imports.
    public init(
        scriptURL: URL,
        isPaused: Bool = false,
        onError: @escaping (String) -> Void = { print("MGFX: \($0)") }
    ) {
        self.script = .module(scriptURL)
        self.isPaused = isPaused
        self.onError = onError
    }

    /// Runs a classic script with optional local resources. For ES module
    /// imports, use the file-based initializer.
    public init(
        javaScript: String,
        baseURL: URL = Bundle.main.resourceURL ?? Bundle.main.bundleURL,
        isPaused: Bool = false,
        onError: @escaping (String) -> Void = { print("MGFX: \($0)") }
    ) {
        self.script = .inline(javaScript, baseURL)
        self.isPaused = isPaused
        self.onError = onError
    }

    public var body: some View {
        CanvasHost(script: script, paused: isPaused, onError: onError)
            .id(script)
    }
}

private enum Script: Hashable {
    case module(URL)
    case inline(String, URL)
}

#if os(macOS)
private typealias PlatformView = NSView
#else
private typealias PlatformView = UIView
#endif

@MainActor
private struct CanvasHost {
    let script: Script
    let paused: Bool
    let onError: (String) -> Void

    func makeCoordinator() -> Coordinator {
        Coordinator(script: script, onError: onError)
    }

    @MainActor
    final class Coordinator: NSObject {
        private weak var view: PlatformView?
        private var displayLink: CADisplayLink?
        private var renderer: MGFXRenderer?
        private var onError: (String) -> Void
        private var previousFrame: CFTimeInterval?
        private var elapsed: CFTimeInterval = 0

        init(script: Script, onError: @escaping (String) -> Void) {
            switch script {
            case .module(let url):
                renderer = MGFXRenderer(scriptURL: url)
            case .inline(let source, let baseURL):
                renderer = MGFXRenderer(javaScript: source, baseURL: baseURL)
            }
            self.onError = onError
        }

        func makeView() -> PlatformView {
            let view = PlatformView(frame: .zero)
            self.view = view
            #if os(macOS)
            let link = view.displayLink(target: self, selector: #selector(tick))
            #else
            let link = CADisplayLink(target: self, selector: #selector(tick))
            #endif
            link.add(to: .main, forMode: .common)
            displayLink = link
            return view
        }

        func update(_ host: CanvasHost) {
            onError = host.onError
            if host.paused { previousFrame = nil }
            displayLink?.isPaused = host.paused
        }

        @objc private func tick(_ link: CADisplayLink) {
            guard let view, view.window != nil, view.bounds.width >= 1, view.bounds.height >= 1 else {
                previousFrame = nil
                return
            }
            if let previousFrame { elapsed += link.timestamp - previousFrame }
            previousFrame = link.timestamp
            if let error = renderer?.draw(in: view, atTime: elapsed * 1000) {
                stop()
                onError(error)
            }
        }

        func stop() {
            displayLink?.invalidate()
            displayLink = nil
            renderer = nil
        }
    }
}

#if os(macOS)
extension CanvasHost: NSViewRepresentable {
    func makeNSView(context: Context) -> NSView { context.coordinator.makeView() }
    func updateNSView(_ view: NSView, context: Context) { context.coordinator.update(self) }
    static func dismantleNSView(_ view: NSView, coordinator: Coordinator) { coordinator.stop() }
}
#else
extension CanvasHost: UIViewRepresentable {
    func makeUIView(context: Context) -> UIView { context.coordinator.makeView() }
    func updateUIView(_ view: UIView, context: Context) { context.coordinator.update(self) }
    static func dismantleUIView(_ view: UIView, coordinator: Coordinator) { coordinator.stop() }
}
#endif
