import SwiftUI

struct SponzaPane: View {
    @Bindable var parameters: SceneParameters

    private func moveButton(_ title: String, direction: Int32) -> some View {
        let labels = ["Move forward", "Move backward", "Strafe left", "Strafe right", "Ascend", "Descend"]
        return Text(title)
            .frame(maxWidth: .infinity, minHeight: 32)
            .background(.quaternary, in: RoundedRectangle(cornerRadius: 8))
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 0)
                .onChanged { _ in parameters.sponzaMovement.insert(direction) }
                .onEnded { _ in parameters.sponzaMovement.remove(direction) })
            .accessibilityLabel(labels[Int(direction)])
            .accessibilityAddTraits(.isButton)
            .accessibilityAction {
                parameters.sponzaMovement.insert(direction)
                Task { @MainActor in
                    try? await Task.sleep(for: .milliseconds(150))
                    parameters.sponzaMovement.remove(direction)
                }
            }
            .onDisappear { parameters.sponzaMovement.remove(direction) }
    }

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 18) {
                Text("Explore the Sponza atrium")
                    .font(.subheadline).foregroundStyle(.secondary)
                GroupBox("Day & night") {
                    VStack(spacing: 12) {
                        ParameterSlider("Time of day", value: $parameters.sponza.timeOfDay, in: 0...24, suffix: " h", digits: 1)
                        ParameterSlider("Cycle speed", value: $parameters.sponza.cycleSpeed, in: 0...10, suffix: "×", digits: 1)
                        Text("At 1×, one hour passes every ten seconds. Fireflies appear after dusk.")
                            .font(.caption).foregroundStyle(.secondary)
                    }.padding(8)
                }
                GroupBox("Camera") {
                    VStack(alignment: .leading, spacing: 12) {
                        Toggle("Walk through", isOn: $parameters.sponza.firstPerson)
                        if parameters.sponza.firstPerson {
                            ParameterSlider("Move speed", value: $parameters.sponza.moveSpeed, in: 0.1...20, suffix: " m/s", digits: 1)
                            HStack {
                                moveButton("←", direction: 2)
                                moveButton("↑", direction: 0)
                                moveButton("↓", direction: 1)
                                moveButton("→", direction: 3)
                            }
                            HStack {
                                moveButton("Ascend", direction: 4)
                                moveButton("Descend", direction: 5)
                            }
                            Text("Drag to look. Click the scene, then use WASD to move and Q / E to descend / ascend.")
                                .font(.caption).foregroundStyle(.secondary)
                        } else {
                            Text("Drag to orbit. Scroll or pinch to zoom.")
                                .font(.caption).foregroundStyle(.secondary)
                        }
                        Button("Reset camera", systemImage: "viewfinder") { parameters.resetSponzaCamera = true }
                    }.padding(8)
                }
                GroupBox("Image") {
                    VStack(spacing: 12) {
                        Picker("View", selection: $parameters.sponza.visualization) {
                            ForEach(Array(["Final", "Albedo", "Normals", "Metallic", "Roughness", "Depth", "Shadow cascades", "Ambient occlusion"].enumerated()), id: \.offset) { index, title in
                                Text(title).tag(Int32(index))
                            }
                        }
                        ParameterSlider("Exposure", value: $parameters.sponza.exposure, in: 0.1...8)
                        Toggle("Temporal anti-aliasing", isOn: $parameters.sponza.taa)
                        if parameters.sponza.taa {
                            ParameterSlider("Temporal blend", value: $parameters.sponza.taaBlend, in: 0.01...0.5)
                        }
                    }.padding(8)
                }
                GroupBox("Lighting") {
                    VStack(spacing: 12) {
                        ParameterSlider("Sun", value: $parameters.sponza.sunIntensity, in: 0...3)
                        ParameterSlider("Ambient", value: $parameters.sponza.ambient, in: 0...0.5)
                        Toggle("Shadows", isOn: $parameters.sponza.shadows)
                        if parameters.sponza.shadows {
                            ParameterSlider("Shadow bias", value: $parameters.sponza.shadowBias, in: 0...0.02, digits: 4)
                        }
                        Toggle("Environment lighting", isOn: $parameters.sponza.ibl)
                        if parameters.sponza.ibl {
                            ParameterSlider("Diffuse", value: $parameters.sponza.iblDiffuse, in: 0...1)
                            ParameterSlider("Specular", value: $parameters.sponza.iblSpecular, in: 0...2)
                        }
                        Toggle("Tiled lighting", isOn: $parameters.sponza.tiledLighting)
                        if parameters.sponza.tiledLighting {
                            ParameterSlider("Lights", value: $parameters.sponza.tiledLights, in: 0...1024)
                        }
                        Toggle("Show light orbs", isOn: $parameters.sponza.lightOrbs)
                    }.padding(8)
                }
                GroupBox("Ambient occlusion") {
                    VStack(spacing: 12) {
                        Toggle("Enable", isOn: $parameters.sponza.ssao)
                        if parameters.sponza.ssao {
                            ParameterSlider("Radius", value: $parameters.sponza.ssaoRadius, in: 0.1...2)
                            ParameterSlider("Intensity", value: $parameters.sponza.ssaoIntensity, in: 0.5...3)
                            ParameterSlider("Bias", value: $parameters.sponza.ssaoBias, in: 0...0.1, digits: 3)
                        }
                    }.padding(8)
                }
                GroupBox("Reflections") {
                    VStack(spacing: 12) {
                        Toggle("Screen space reflections", isOn: $parameters.sponza.ssr)
                        if parameters.sponza.ssr {
                            Toggle("Hi-Z acceleration", isOn: $parameters.sponza.hiZ)
                            ParameterSlider("Distance", value: $parameters.sponza.ssrDistance, in: 1...30)
                            ParameterSlider("Thickness", value: $parameters.sponza.ssrThickness, in: 0.01...0.5)
                            ParameterSlider("Steps", value: $parameters.sponza.ssrSteps, in: 16...128)
                        }
                    }.padding(8)
                }
                GroupBox("Bloom") {
                    VStack(spacing: 12) {
                        Toggle("Enable", isOn: $parameters.sponza.bloom)
                        if parameters.sponza.bloom {
                            ParameterSlider("Threshold", value: $parameters.sponza.bloomThreshold, in: 0...10)
                            ParameterSlider("Intensity", value: $parameters.sponza.bloomIntensity, in: 0...2)
                        }
                    }.padding(8)
                }
            }
        }
        .toggleStyle(.switch)
    }
}
