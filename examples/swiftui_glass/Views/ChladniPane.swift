import SwiftUI

struct ChladniPane: View {
    @Bindable var parameters: SceneParameters

    private func value<T>(_ key: WritableKeyPath<MGFXChladniSettings, T>) -> Binding<T> {
        Binding(get: { parameters.chladni[keyPath: key] }, set: {
            parameters.chladni[keyPath: key] = $0
            if key == \MGFXChladniSettings.frequency ||
                (key == \MGFXChladniSettings.drive && !parameters.chladni.drive) {
                parameters.chladni.tour = false
            }
            parameters.chladniRevision += 1
        })
    }

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                Picker("Preset", selection: $parameters.chladniPreset) {
                    Text("Steel plate").tag(Int32(0))
                    Text("Brass gong").tag(Int32(1))
                    Text("Glass pane").tag(Int32(2))
                    Text("Wooden panel").tag(Int32(3))
                    Text("Drum skin").tag(Int32(4))
                }
                .onChange(of: parameters.chladniPreset) { _, preset in
                    let volume = parameters.chladni.volume
                    parameters.chladni = MGFXChladniPresetSettings(preset)
                    parameters.chladni.volume = volume
                    parameters.chladniRevision += 1
                }
                Text("Click to strike, drag to scrape. Right-drag moves the driver. Click the spectrum to tune.")
                    .font(.caption).foregroundStyle(.secondary)
                Toggle("Drive the plate", isOn: value(\.drive))
                Toggle("Tour resonances", isOn: value(\.tour))
                Text("Driver: \(parameters.chladniFrequency, format: .number.precision(.fractionLength(1))) Hz")
                    .monospacedDigit()
                ParameterSlider("Frequency", value: value(\.frequency), in: 20...8000, suffix: " Hz", digits: 1)
                HStack {
                    Button("Previous") { parameters.chladniAction = 3 }
                    Button("Next resonance") { parameters.chladniAction = 4 }
                }
                ParameterSlider("Drive level", value: value(\.driveLevel), in: 0...1)
                HStack {
                    Button("Strike") { parameters.chladniAction = 0 }
                    Button("Damp") { parameters.chladniAction = 1 }
                    Button("Scatter") { parameters.chladniAction = 2 }
                }
                DisclosureGroup("Plate") {
                    VStack(spacing: 12) {
                        ParameterSlider("Fundamental", value: value(\.fundamental), in: 5...150, suffix: " Hz")
                        ParameterSlider("Stiffness", value: value(\.stiffness), in: 0.5...1)
                        ParameterSlider("Aspect", value: value(\.aspect), in: 1...2)
                        Picker("Edges", selection: value(\.edges)) {
                            Text("Free").tag(Int32(0))
                            Text("Pinned").tag(Int32(1))
                        }
                        ParameterSlider("Damping", value: value(\.damping), in: 0.1...40)
                        ParameterSlider("HF damping", value: value(\.dampingHF), in: 0...20)
                        ParameterSlider("Mode grid", value: value(\.gridSize), in: 8...64)
                        ParameterSlider("Mallet hardness", value: value(\.hardness), in: 200...16000, suffix: " Hz", digits: 0)
                    }.padding(.top, 8)
                }
                DisclosureGroup("Sand") {
                    VStack(spacing: 12) {
                        ParameterSlider("Grains", value: value(\.grains), in: 0...400000, step: 1000)
                        ParameterSlider("Speed", value: value(\.sandSpeed), in: 0...0.02, digits: 4)
                        ParameterSlider("Settle", value: value(\.settle), in: 0...1)
                        ParameterSlider("Line width", value: value(\.spread), in: 0...0.5)
                        ParameterSlider("Grain size", value: value(\.grainSize), in: 0.5...3)
                        ParameterSlider("Brightness", value: value(\.brightness), in: 0.02...1)
                        ParameterSlider("Field tint", value: value(\.fieldTint), in: 0...1)
                    }.padding(.top, 8)
                }
                ParameterSlider("Volume", value: value(\.volume), in: 0...1)
                ParameterSlider("Gain", value: value(\.gain), in: 0.1...4)
                if !parameters.chladniAudioAvailable {
                    Text("Audio output unavailable. The plate simulation continues silently.")
                        .font(.caption).foregroundStyle(.secondary)
                }
            }
        }
    }
}
