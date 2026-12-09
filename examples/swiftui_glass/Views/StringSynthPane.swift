import SwiftUI

struct StringSynthPane: View {
    @Bindable var parameters: SceneParameters

    private func value<T>(_ key: WritableKeyPath<MGFXSynthSettings, T>) -> Binding<T> {
        Binding(get: { parameters.synth[keyPath: key] }, set: {
            parameters.synth[keyPath: key] = $0
            if key == \MGFXSynthSettings.scale { parameters.synth.chord = 0 }
            parameters.synthRevision += 1
        })
    }

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                Picker("Scale", selection: value(\.scale)) {
                    Text("C Major").tag(Int32(0))
                    Text("Hijaz").tag(Int32(1))
                    Text("Bayati").tag(Int32(2))
                    Text("Phrygian Dominant").tag(Int32(3))
                    Text("Double Harmonic").tag(Int32(4))
                    Text("Hungarian Minor").tag(Int32(5))
                }
                Picker("Chord / mode", selection: value(\.chord)) {
                    ForEach(Array(parameters.synthChords.enumerated()), id: \.offset) { index, name in
                        Text(name).tag(Int32(index))
                    }
                }
                Text("Choose a chord bar, then drag across the strings to strum. Pull a string and release to pluck.")
                    .font(.caption).foregroundStyle(.secondary)
                Button("Strum chord", systemImage: "waveform") { parameters.synthStrum = true }
                    .disabled(parameters.paused)
                Toggle("Arpeggiator", isOn: value(\.arpeggiator))
                if parameters.synth.arpeggiator {
                    Picker("Pattern", selection: value(\.pattern)) {
                        ForEach(Array(["Up", "Down", "Up-Down", "Random", "Tremolo", "Cascade"].enumerated()), id: \.offset) { index, name in
                            Text(name).tag(Int32(index))
                        }
                    }
                    Picker("Division", selection: value(\.division)) {
                        ForEach(Array(["1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"].enumerated()), id: \.offset) { index, name in
                            Text(name).tag(Int32(index))
                        }
                    }
                    ParameterSlider("Tempo", value: value(\.tempo), in: 40...300, suffix: " BPM", digits: 0)
                }
                Toggle("Sympathetic resonance", isOn: value(\.resonance))
                if parameters.synth.resonance {
                    ParameterSlider("Resonance amount", value: value(\.resonanceAmount), in: 0...1)
                }
                ParameterSlider("Volume", value: value(\.volume), in: 0...1)
                ParameterSlider("Damping", value: value(\.damping), in: 0...10)
                if !parameters.synthAudioAvailable {
                    Text("Audio output unavailable. Check your output device and reselect the scene to retry.")
                        .font(.caption).foregroundStyle(.secondary)
                }
                DisclosureGroup("Performance") {
                    VStack(alignment: .leading, spacing: 6) {
                        Text("Compute: \(parameters.synthComputeTime, format: .number.precision(.fractionLength(2))) ms")
                        Text("Audio buffer: \(parameters.synthBufferUsage * 100, format: .number.precision(.fractionLength(0)))%")
                        Text("Underruns: \(parameters.synthUnderruns)")
                        Text("Voices: \(parameters.synthVoices) / 16")
                    }.font(.caption.monospacedDigit())
                }
            }
        }
    }
}
