// swift-tools-version: 6.0
import Foundation
import PackageDescription

// Opt in to a local build with a path relative to this package.
let binary: Target
if let path = ProcessInfo.processInfo.environment["MGFX_LOCAL_XCFRAMEWORK"], !path.isEmpty {
    binary = .binaryTarget(name: "MGFX", path: path)
} else {
    binary = .binaryTarget(
        name: "MGFX",
        url: "https://github.com/olilarkin/mgfx/releases/download/v0.0.3/MGFX.xcframework.zip",
        checksum: "524f6d27e6cee9b1dc970139d0ae7ad2e2648e39454a0351897b97709f1df892"
    )
}

let package = Package(
    name: "MGFXSwiftUI",
    platforms: [.macOS(.v15), .iOS("16.4"), .visionOS(.v1)],
    products: [
        .library(name: "MGFXSwiftUI", targets: ["MGFXSwiftUI"])
    ],
    targets: [
        binary,
        .target(
            name: "MGFXBridge",
            dependencies: ["MGFX"],
            path: "swift/Sources/MGFXBridge",
            linkerSettings: [
                .linkedLibrary("c++"),
                .linkedFramework("AudioToolbox"),
                .linkedFramework("AVFoundation"),
                .linkedFramework("CoreFoundation"),
                .linkedFramework("CoreGraphics"),
                .linkedFramework("CoreHaptics"),
                .linkedFramework("CoreText"),
                .linkedFramework("CoreVideo"),
                .linkedFramework("Foundation"),
                .linkedFramework("GameController"),
                .linkedFramework("IOSurface"),
                .linkedFramework("Metal"),
                .linkedFramework("QuartzCore"),
                .linkedLibrary("curl", .when(platforms: [.macOS])),
                .linkedFramework("AppKit", .when(platforms: [.macOS])),
                .linkedFramework("Carbon", .when(platforms: [.macOS])),
                .linkedFramework("CoreAudio", .when(platforms: [.macOS])),
                .linkedFramework("CoreMedia", .when(platforms: [.macOS])),
                .linkedFramework("CoreServices", .when(platforms: [.macOS])),
                .linkedFramework("ForceFeedback", .when(platforms: [.macOS])),
                .linkedFramework("IOKit", .when(platforms: [.macOS])),
                .linkedFramework("UniformTypeIdentifiers", .when(platforms: [.macOS])),
                .linkedFramework("WebKit", .when(platforms: [.macOS])),
                .linkedFramework("CoreMotion", .when(platforms: [.iOS, .visionOS])),
                .linkedFramework("UIKit", .when(platforms: [.iOS, .visionOS])),
                .linkedFramework("CoreBluetooth", .when(platforms: [.iOS])),
                .linkedFramework("OpenGLES", .when(platforms: [.iOS]))
            ]
        ),
        .target(
            name: "MGFXSwiftUI",
            dependencies: ["MGFXBridge"],
            path: "swift/Sources/MGFXSwiftUI"
        ),
        .testTarget(
            name: "MGFXSwiftUITests",
            dependencies: ["MGFXSwiftUI", "MGFXBridge"],
            path: "swift/Tests/MGFXSwiftUITests"
        )
    ],
    cxxLanguageStandard: .cxx20
)
