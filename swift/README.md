# MGFXSwiftUI

`MGFXView` runs an MGFX JavaScript sketch in a SwiftUI layout on macOS 15+, iOS 16.4+ and visionOS 1+. SwiftPM downloads the [MGFX v0.0.3 XCFramework](https://github.com/olilarkin/mgfx/releases/tag/v0.0.3) and verifies its checksum. The package handles the C++ bridge and platform-specific libraries.

## Use in another app

Add the MGFX repository root as a local Swift package in Xcode and select the **MGFXSwiftUI** library. In a SwiftPM client with a sibling checkout, use `.package(path: "../mgfx")` and add `.product(name: "MGFXSwiftUI", package: "mgfx")` to the target dependencies.

```swift
import MGFXSwiftUI
import SwiftUI

struct Sketch: View {
    let url: URL
    @State private var paused = false
    @State private var revision = 0

    var body: some View {
        VStack {
            MGFXView(scriptURL: url, isPaused: paused) { message in
                print(message)
            }
            .id(revision)
            HStack {
                Button(paused ? "Resume" : "Pause") { paused.toggle() }
                Button("Reload") { revision += 1 }
            }
        }
    }
}
```

Use a local file URL for ES modules. Relative imports and resources resolve from the entry file's directory. For files selected in a sandboxed app, retain security-scoped access while the sketch is running. Select the containing folder if a script needs sibling files.

For a self-contained script you can pass source directly. The optional `baseURL` for resources defaults to the main bundle's resource directory.

```swift
MGFXView(javaScript: """
    function frame(t) {
        ctx.fillStyle = "#121526";
        ctx.fillRect(0, 0, canvas.width, canvas.height);
        ctx.fillStyle = "#4affdf";
        ctx.fillRect((canvas.width - 40) * (0.5 + 0.5 * Math.sin(t / 800)), 20, 40, 40);
        requestAnimationFrame(frame);
    }
    requestAnimationFrame(frame);
    """)
    .frame(height: 80)
```

Each view owns an embedded MGFX context. Changing the URL or source starts a fresh context. Pausing suspends the animation clock and JS timers. An error stops rendering and calls `onError` with diagnostics. Use trusted scripts because JavaScript runs on the app's main thread with the host's permissions. The [MGFX JavaScript API](https://github.com/olilarkin/mgfx/blob/v0.0.3/types/mgfx.d.ts) depends on the features in each binary slice.

### Native widgets

The view forwards keyboard and pointer events to widgets before JavaScript event listeners run. Use Tab or Shift-Tab to move focus, arrow keys to adjust controls, and Space or Return to activate a button.

The published v0.0.3 binary has one process-wide widget binding. The first view to start holds it until that view is released, even if its script only draws to the canvas. Other views can draw concurrently, but accessing `mgfx.root` or `mgfx.getWidgetByTag` in those views reports an error. To use native widgets in multiple views, build the XCFramework from this branch and select it as shown below. Each sketch then owns its widget IDs and callbacks.

## Development

Run `swift test` from the MGFX root on a Mac with a display and Metal. The tests cover the SwiftUI lifecycle, module imports, timers, resizing, frame pixels, keyboard input, multi-view teardown and error recovery.

To test changes to the native library, build the XCFramework and set `MGFX_LOCAL_XCFRAMEWORK` to a path relative to the package root.

```sh
make xcframework
MGFX_LOCAL_XCFRAMEWORK=build/MGFX.xcframework swift test
```

Leave the variable unset to use the published binary. When updating the binary pin in [Package.swift](../Package.swift), use a release that already has an XCFramework archive. Compute its checksum with `swift package compute-checksum MGFX.xcframework.zip` and update the URL and checksum together.
