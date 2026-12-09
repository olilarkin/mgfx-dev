import SwiftUI
import UniformTypeIdentifiers

struct OscilloscopePane: View {
    @Bindable var parameters: SceneParameters
    @State private var tab = PaneTab.signal
    @State private var importingAudio = false
    @Environment(\.self) private var environment

    private enum PaneTab: String, CaseIterable {
        case signal = "Signal", display = "Display", style = "Style", audio = "Audio"
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            Picker("Controls", selection: $tab) {
                ForEach(PaneTab.allCases, id: \.self) { Text($0.rawValue).tag($0) }
            }
            .pickerStyle(.segmented)
            .labelsHidden()
            ScrollView {
                VStack(alignment: .leading, spacing: 20) {
                    switch tab {
                    case .signal: signalControls
                    case .display: displayControls
                    case .style: styleControls
                    case .audio: audioControls
                    }
                }
                .padding(.trailing, 4)
                .padding(.vertical, 4)
            }
            .scrollBounceBehavior(.basedOnSize)
            .frame(idealHeight: 470)
            HStack {
                Circle().fill(parameters.scopeTriggered ? Color.green : Color.secondary)
                    .frame(width: 6, height: 6)
                Text(parameters.triggerStatus)
                    .font(.caption.monospaced())
                    .lineLimit(1)
                    .frame(width: 108, alignment: .leading)
                Spacer()
                Text(parameters.scope.sampleCount == 4 ? "4× MSAA" : "1× MSAA")
                    .font(.caption)
                    .foregroundStyle(.secondary)
            }
            .frame(height: 20)
        }
        .fileImporter(isPresented: $importingAudio, allowedContentTypes: [.audio]) { result in
            switch result {
            case .success(let url): parameters.pendingAudioAction = .load(url)
            case .failure(let error): parameters.audioError = error.localizedDescription
            }
        }
    }

    private var signalControls: some View {
        Group {
            Picker("Source", selection: $parameters.scope.signalSource) {
                Text("Quadrature oscillator").tag(Int32(0))
                Text("Sine wave").tag(Int32(1))
                Text("Square wave").tag(Int32(2))
                Text("Sawtooth").tag(Int32(3))
                Text("FM synthesis").tag(Int32(4))
                Text("Lissajous pattern").tag(Int32(5))
                Text("Noise").tag(Int32(6))
                Text("Audio file").tag(Int32(7))
            }
            if parameters.scope.signalSource == 7 {
                Text(parameters.audioFileName ?? "Choose a recording in the Audio tab.")
                    .foregroundStyle(.secondary)
            } else {
                ParameterSlider("Frequency", value: $parameters.scope.frequency, in: 0.1...20, suffix: " Hz")
                if parameters.scope.signalSource < 6 {
                    Toggle("Stable phase", isOn: $parameters.scope.syncMode)
                }
                if parameters.scope.signalSource == 0 || parameters.scope.signalSource == 5 {
                    ParameterSlider("Frequency ratio", value: $parameters.scope.freqRatio, in: 1...8)
                    ParameterSlider("Phase offset", value: $parameters.scope.phaseOffset, in: 0...(2 * .pi), suffix: " rad")
                }
                if parameters.scope.signalSource == 4 {
                    ParameterSlider("Modulation frequency", value: $parameters.scope.modFrequency, in: 0.1...10, suffix: " Hz")
                    ParameterSlider("Modulation depth", value: $parameters.scope.modDepth, in: 0...5)
                }
            }
            Divider()
            Picker("Mode", selection: $parameters.scope.displayMode) {
                Text("Waveform").tag(Int32(0))
                Text("Lissajous (XY)").tag(Int32(1))
                Text("Goniometer").tag(Int32(2))
            }
            ParameterSlider("Amplitude", value: $parameters.scope.amplitude, in: 0.1...2, suffix: "×")
            if parameters.scope.displayMode == 0 {
                Toggle("Dual channel", isOn: $parameters.scope.dualChannel)
            }
            timebase
        }
    }

    private var timebase: some View {
        VStack(alignment: .leading, spacing: 4) {
            HStack {
                Text("Time per division")
                Spacer()
                Text(parameters.scope.timePerDiv < 1
                     ? String(format: "%.1f ms", parameters.scope.timePerDiv * 1000)
                     : String(format: "%.2f s", parameters.scope.timePerDiv))
                    .monospacedDigit().foregroundStyle(.secondary)
            }
            Slider(value: Binding(get: { log10(Double(parameters.scope.timePerDiv) * 1000) },
                                  set: { parameters.scope.timePerDiv = Float(pow(10, $0) / 1000) }),
                   in: 0...4) { Text("Time per division") }
                .labelsHidden()
                .controlSize(.large)
                .frame(minHeight: 32)
        }
    }

    private var displayControls: some View {
        Group {
            Toggle("Trigger synchronization", isOn: $parameters.scope.triggerEnabled)
            if parameters.scope.triggerEnabled {
                Picker("Trigger mode", selection: $parameters.scope.triggerMode) {
                    Text("Auto").tag(Int32(0))
                    Text("Normal").tag(Int32(1))
                    Text("Single shot").tag(Int32(2))
                }
                if parameters.scope.triggerMode == 2 {
                    Button(parameters.scopeArmed ? "Re-arm trigger" : "Arm trigger") {
                        parameters.shouldArm = true
                    }
                }
                Picker("Edge", selection: $parameters.scope.triggerEdge) {
                    Text("Rising").tag(Int32(0))
                    Text("Falling").tag(Int32(1))
                }
                Picker("Trigger channel", selection: $parameters.scope.triggerSource) {
                    Text("Left").tag(Int32(0))
                    Text("Right").tag(Int32(1))
                }
                ParameterSlider("Trigger level", value: $parameters.scope.triggerLevel, in: -1...1)
                ParameterSlider("Pre-trigger", value: $parameters.scope.preTriggerPercent, in: 0...50, suffix: "%", digits: 0)
                ParameterSlider("Holdoff", value: $parameters.scope.holdoffTime, in: 0...100, suffix: " ms", digits: 1)
            }
            Divider()
            Toggle("Grid", isOn: $parameters.scope.showGrid)
            if parameters.scope.showGrid {
                ParameterSlider("Grid opacity", value: $parameters.scope.gridOpacity, in: 0...1)
                ParameterSlider("Divisions", value: $parameters.scope.gridDivisions, in: 2...20)
            }
            ParameterSlider("Zoom", value: $parameters.scope.zoom, in: 0.1...10, suffix: "×")
            ParameterSlider("Horizontal pan", value: $parameters.scope.panX, in: -2...2)
            ParameterSlider("Vertical pan", value: $parameters.scope.panY, in: -2...2)
            Button("Reset view") {
                parameters.scope.zoom = 1
                parameters.scope.panX = 0
                parameters.scope.panY = 0
            }
            Picker("Anti-aliasing", selection: $parameters.scope.sampleCount) {
                Text("Off").tag(Int32(1))
                Text("4× MSAA").tag(Int32(4))
            }
        }
    }

    private var styleControls: some View {
        Group {
            Picker("Trace", selection: $parameters.scope.renderMode) {
                Text("Lines").tag(Int32(0))
                Text("Particles").tag(Int32(1))
            }
            ParameterSlider("Persistence", value: $parameters.scope.phosphorPersistence, in: 0...0.99)
            ParameterSlider("Trace intensity", value: $parameters.scope.phosphorIntensity, in: 0.5...5)
            ColorPicker("Trace color", selection: traceColor, supportsOpacity: false)
            ColorPicker("Background", selection: backgroundColor, supportsOpacity: false)
            if parameters.scope.renderMode == 0 {
                ParameterSlider("Line width", value: $parameters.scope.lineWidth, in: 1...8, suffix: " px")
            } else {
                ParameterSlider("Particles", value: $parameters.scope.particleCount, in: 512...16384, step: 128)
                ParameterSlider("Particle size", value: $parameters.scope.particleSize, in: 1...12, suffix: " px")
                ParameterSlider("Jitter", value: $parameters.scope.particleJitter, in: 0...0.02, digits: 4)
                ParameterSlider("Velocity brightness", value: $parameters.scope.velocityIntensity, in: 0...2)
            }
            Toggle("Hue LFO", isOn: $parameters.scope.hueLfoEnabled)
            if parameters.scope.hueLfoEnabled {
                ParameterSlider("LFO rate", value: $parameters.scope.hueLfoRate, in: 0.05...5, suffix: " Hz")
                ParameterSlider("LFO depth", value: $parameters.scope.hueLfoDepth, in: 0...1)
            }
            bloomControls
            crtControls
        }
    }

    private var bloomControls: some View {
        Group {
            Divider()
            Text("Bloom").font(.headline)
            ParameterSlider("Bloom threshold", value: $parameters.scope.bloomThreshold, in: 0...1)
            ParameterSlider("Bloom intensity", value: $parameters.scope.bloomIntensity, in: 0...5)
            ParameterSlider("Blur passes", value: $parameters.scope.bloomPasses, in: 1...5)
        }
    }

    private var crtControls: some View {
        Group {
            Divider()
            Toggle("CRT effect", isOn: $parameters.scope.enableCRT)
            if parameters.scope.enableCRT {
                ParameterSlider("Scanlines", value: $parameters.scope.crtScanlineIntensity, in: 0...0.5)
                ParameterSlider("Curvature", value: $parameters.scope.crtCurvature, in: 0...0.1)
                ParameterSlider("Chromatic aberration", value: $parameters.scope.crtChromatic, in: 0...0.01, digits: 4)
                ParameterSlider("Vignette", value: $parameters.scope.crtVignette, in: 0...1)
                ParameterSlider("Flicker", value: $parameters.scope.crtFlicker, in: 0...0.1)
            }
        }
    }

    private var audioControls: some View {
        Group {
            Button("Open audio file…", systemImage: "folder") { importingAudio = true }
            if let fileName = parameters.audioFileName {
                Text(fileName).font(.headline).lineLimit(2)
                HStack {
                    Button(parameters.audioPlaying ? "Pause audio" : "Play audio",
                           systemImage: parameters.audioPlaying ? "pause.fill" : "play.fill") {
                        parameters.scope.signalSource = 7
                        parameters.pendingAudioAction = parameters.audioPlaying ? .pause : .play
                    }
                    Button("Stop", systemImage: "stop.fill") { parameters.pendingAudioAction = .stop }
                }
                if parameters.audioDuration > 0 {
                    Slider(value: Binding(get: { Double(parameters.audioPosition) },
                                          set: { parameters.pendingAudioAction = .seek(Float($0)) }),
                           in: 0...Double(parameters.audioDuration)) { Text("Playback position") }
                    HStack {
                        Text(String(format: "%.1f s", parameters.audioPosition))
                        Spacer()
                        Text(String(format: "%.1f s", parameters.audioDuration))
                    }.font(.caption.monospacedDigit()).foregroundStyle(.secondary)
                }
                Toggle("Loop", isOn: $parameters.scope.playbackLoop)
                ParameterSlider("Playback volume", value: $parameters.scope.playbackVolume, in: 0...1)
            } else {
                Text("Open WAV, MP3, OGG, or FLAC audio to visualize its stereo waveform.")
                    .font(.subheadline).foregroundStyle(.secondary)
            }
            if let error = parameters.audioError {
                Text(error).font(.caption).foregroundStyle(.red)
            }
            Divider()
            Toggle("Listen to generator", isOn: $parameters.scope.audioOutputEnabled)
                .disabled(parameters.scope.signalSource == 7)
            if parameters.scope.audioOutputEnabled {
                ParameterSlider("Generator volume", value: $parameters.scope.audioOutputVolume, in: 0...1)
                Text("The generator frequency is scaled ×440 for audible playback.")
                    .font(.caption).foregroundStyle(.secondary)
            }
        }
    }

    private var traceColor: Binding<Color> {
        Binding(get: {
            Color(.sRGB, red: Double(parameters.scope.traceRed),
                  green: Double(parameters.scope.traceGreen), blue: Double(parameters.scope.traceBlue))
        }, set: {
            let color = $0.resolve(in: environment)
            parameters.scope.traceRed = color.red
            parameters.scope.traceGreen = color.green
            parameters.scope.traceBlue = color.blue
        })
    }

    private var backgroundColor: Binding<Color> {
        Binding(get: {
            Color(.sRGB, red: Double(parameters.scope.backgroundRed),
                  green: Double(parameters.scope.backgroundGreen), blue: Double(parameters.scope.backgroundBlue))
        }, set: {
            let color = $0.resolve(in: environment)
            parameters.scope.backgroundRed = color.red
            parameters.scope.backgroundGreen = color.green
            parameters.scope.backgroundBlue = color.blue
        })
    }
}
