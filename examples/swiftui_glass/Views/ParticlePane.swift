import SwiftUI

struct ParticlePane: View {
    @Bindable var parameters: SceneParameters

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                Picker("Shape", selection: $parameters.particleShape) {
                    Text("Sphere").tag(Int32(0))
                    Text("Cube").tag(Int32(1))
                    Text("Helix").tag(Int32(2))
                    Text("Torus").tag(Int32(3))
                }
                Button("Restore selected shape") { parameters.restoreParticleShape = true }
                Text("20,000 particles · Drag to orbit · Scroll to zoom")
                    .font(.caption).foregroundStyle(.secondary)
                ParameterSlider("Morph speed", value: $parameters.particleMorph, in: 0.01...0.3)
                ParameterSlider("Particle size", value: $parameters.particleSize, in: 0.003...0.05, digits: 3)
                ParameterSlider("Falloff", value: $parameters.particleFalloff, in: 0.5...5)
                Divider()
                Text("Bloom").font(.headline)
                ParameterSlider("Threshold", value: $parameters.particleThreshold, in: 0...2)
                ParameterSlider("Intensity", value: $parameters.particleIntensity, in: 0...5)
                ParameterSlider("Blur passes", value: $parameters.particleBlur, in: 1...5)
                Button("Reset camera") { parameters.resetParticleCamera = true }
                Divider()
                Text("Custom shape").font(.headline)
                Picker("Source", selection: $parameters.particleSourceKind) {
                    Text("JavaScript").tag(Int32(0))
                    Text("Text").tag(Int32(1))
                    Text("SVG path").tag(Int32(2))
                }
                TextEditor(text: $parameters.particleSource)
                    .font(.system(.caption, design: .monospaced))
                    .frame(height: 160)
                    .accessibilityLabel("Custom particle shape source")
                Button("Apply shape") { parameters.applyParticleSource = true }
                if !parameters.particleError.isEmpty {
                    Text(parameters.particleError).font(.caption).foregroundStyle(.red)
                        .textSelection(.enabled)
                }
            }
        }
    }
}
