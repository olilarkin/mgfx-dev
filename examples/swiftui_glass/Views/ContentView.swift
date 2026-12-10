import SwiftUI

struct ContentView: View {
    @State private var parameters = SceneParameters()
    #if os(iOS)
    @State private var showControls = false
    #else
    @State private var showControls = true
    #endif
    @Environment(\.scenePhase) private var scenePhase

    var body: some View {
        GeometryReader { geometry in
            ZStack(alignment: .bottomTrailing) {
                MGFXSurface(parameters: parameters, active: scenePhase == .active, controlsVisible: showControls)
                    .ignoresSafeArea(edges: (parameters.scene == .chladni || parameters.scene == .stringSynth) ? [] : .all)
                if let failure = parameters.failure {
                    ContentUnavailableView("Renderer unavailable", systemImage: "exclamationmark.triangle",
                                           description: Text(failure))
                }
                if showControls {
                    if parameters.scene == .javascript || parameters.scene == .shader {
                        Group {
                            if parameters.scene == .shader {
                                ShaderPane(parameters: parameters)
                            } else {
                                JavaScriptPane(parameters: parameters)
                            }
                        }
                            .frame(width: min(620, max(240, geometry.size.width - 48)),
                                   height: min(680, max(240, geometry.size.height - 48)))
                            .padding(24)
                    } else {
                        TweakPane(parameters: parameters, maximumHeight: min(650, max(180, geometry.size.height - 48)))
                            .frame(width: min(330, max(220, geometry.size.width - 48)))
                            .padding(24)
                            .transition(.move(edge: .trailing).combined(with: .opacity))
                    }
                }
            }
        }
        .overlay(alignment: .topLeading) {
            if parameters.showFPS {
                Text("\(parameters.fps, format: .number.precision(.fractionLength(1))) FPS")
                    .font(.system(.caption, design: .monospaced).weight(.medium))
                    .padding(.horizontal, 12)
                    .padding(.vertical, 8)
                    .background(.regularMaterial, in: Capsule())
                    .padding(16)
                    .allowsHitTesting(false)
                    .accessibilityLabel("Frames per second")
                    .accessibilityValue(parameters.fps.formatted(.number.precision(.fractionLength(1))))
            }
        }
        .toolbar {
            ToolbarItem(placement: .principal) {
                Picker("Scene", selection: $parameters.scene) {
                    ForEach(DemoScene.allCases) { scene in
                        Text(scene.title).tag(scene)
                    }
                }
                #if os(iOS)
                .pickerStyle(.menu)
                #else
                .pickerStyle(.segmented)
                .frame(maxWidth: 800)
                #endif
            }
            ToolbarItem {
                Toggle(isOn: $parameters.showFPS) {
                    Label("FPS", systemImage: "speedometer")
                }
                .toggleStyle(.button)
                .help("Show frames per second")
                .keyboardShortcut("f", modifiers: [.command, .option])
            }
            ToolbarItem {
                Button(parameters.paused ? "Play" : "Pause",
                       systemImage: parameters.paused ? "play.fill" : "pause.fill") {
                    parameters.paused.toggle()
                }
                .keyboardShortcut((parameters.scene == .javascript || parameters.scene == .shader) ? "p" : .space,
                                  modifiers: (parameters.scene == .javascript || parameters.scene == .shader) ? [.command, .option] : [])
                .disabled(parameters.scene == .paragraph)
            }
            ToolbarItem {
                Button("Controls", systemImage: "slider.horizontal.3") {
                    withAnimation { showControls.toggle() }
                }
                .keyboardShortcut("i", modifiers: [.command, .option])
            }
        }
        #if os(macOS)
        .windowToolbarFullScreenVisibility(.onHover)
        #endif
    }
}
