#if os(macOS)
import AppKit
import MGFXBridge
import MGFXSwiftUI
import SwiftUI
import Testing

@Suite(.serialized)
@MainActor
struct RendererTests {
    private func makeWindow() -> NSWindow {
        _ = NSApplication.shared
        return NSWindow(contentRect: NSRect(x: 0, y: 0, width: 320, height: 200),
                        styleMask: .titled, backing: .buffered, defer: false)
    }

    @Test func swiftUIStartsPausedAndReplacesScript() throws {
        let window = makeWindow()
        var errors: [String] = []
        func canvas(_ script: String, paused: Bool) -> MGFXView {
            MGFXView(javaScript: script, isPaused: paused) { errors.append($0) }
        }
        let first = "requestAnimationFrame(() => { throw Error('first frame'); });"
        let host = NSHostingView(rootView: canvas(first, paused: true))
        window.contentView = host
        window.orderFront(nil)
        window.display()
        defer { window.orderOut(nil) }

        RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.15))
        #expect(errors.isEmpty)
        host.rootView = canvas(first, paused: false)
        host.layoutSubtreeIfNeeded()
        for _ in 0..<100 where errors.isEmpty {
            RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.02))
        }
        try #require(errors.count == 1)
        #expect(errors[0].contains("first frame"))

        host.rootView = canvas("throw Error('replacement');", paused: false)
        host.layoutSubtreeIfNeeded()
        for _ in 0..<100 where errors.count == 1 {
            RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.02))
        }
        try #require(errors.count == 2)
        #expect(errors[1].contains("replacement"))
    }

    @Test func moduleImportsTimersAndBackingPixels() async throws {
        let window = makeWindow()
        let view = try #require(window.contentView)
        let folder = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: folder) }

        let entry = folder.appendingPathComponent("main.js")
        let frame = folder.appendingPathComponent("frame.png")
        try "export const color = '#ff0000';".write(
            to: folder.appendingPathComponent("color.js"), atomically: true, encoding: .utf8
        )
        try """
        import {color} from './color.js';
        const capture = new FrameCapture();
        setTimeout(() => requestAnimationFrame(t => {
            if (t !== 100 || canvas.width !== 400 || canvas.height !== 240)
                throw Error('Wrong frame time or canvas size');
            ctx.resetTransform();
            ctx.fillStyle = color;
            ctx.fillRect(0, 0, canvas.width, canvas.height);
            capture.saveToFile(\(String(decoding: try JSONEncoder().encode(frame.path), as: UTF8.self)));
        }), 80);
        """.write(to: entry, atomically: true, encoding: .utf8)

        let renderer = MGFXRenderer(scriptURL: entry)
        #expect(renderer.draw(in: view, atTime: 0) == nil)
        view.setFrameSize(NSSize(width: 400, height: 240))
        #expect(renderer.draw(in: view, atTime: 100) == nil)
        for _ in 0..<100 where !FileManager.default.fileExists(atPath: frame.path) {
            try await Task.sleep(for: .milliseconds(10))
            #expect(renderer.draw(in: view, atTime: 120) == nil)
        }
        let bitmap = try #require(NSBitmapImageRep(data: Data(contentsOf: frame)))
        let size = view.convertToBacking(view.bounds).size
        #expect(bitmap.pixelsWide == Int(size.width))
        #expect(bitmap.pixelsHigh == Int(size.height))
        let color = try #require(bitmap.colorAt(x: bitmap.pixelsWide - 2, y: bitmap.pixelsHigh - 2))
        #expect(color.redComponent > 0.95 && color.greenComponent < 0.05)
        withExtendedLifetime(window) {}
    }

    @Test func errorsAndCleanRestart() throws {
        let window = makeWindow()
        let view = try #require(window.contentView)
        let scripts = [
            ("const bad = ;", "SyntaxError"),
            ("requestAnimationFrame(() => { throw Error('frame failed'); });", "frame failed"),
            ("setTimeout(() => { throw Error('timer failed'); }, 0);", "timer failed")
        ]
        for (source, expected) in scripts {
            let renderer = MGFXRenderer(javaScript: source, baseURL: Bundle.main.bundleURL)
            let error = renderer.draw(in: view, atTime: 0)
            #expect(error?.contains(expected) == true)
        }
        #expect(view.subviews.isEmpty)
        let renderer = MGFXRenderer(javaScript: "requestAnimationFrame(t => ctx.fillRect(0,0,20,20))",
                                    baseURL: Bundle.main.bundleURL)
        #expect(renderer.draw(in: view, atTime: 0) == nil)
        #expect(view.subviews.count == 1)
        withExtendedLifetime((window, renderer)) {}
    }
}
#endif
