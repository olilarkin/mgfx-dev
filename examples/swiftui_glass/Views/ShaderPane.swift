import SwiftUI

struct ShaderPane: View {
    @Bindable var parameters: SceneParameters

    var body: some View {
        CodeEditorPanel(document: parameters.shader, action: "Compile", reset: { parameters.reset() }) {
            VStack(spacing: 8) {
                Picker("Preset", selection: $parameters.shaderPreset) {
                    ForEach(ShaderPreset.allCases) { preset in
                        Text(preset.title).tag(preset)
                    }
                }
                .pickerStyle(.menu)
                .help("Switch shader presets; each preset keeps its own edits")
                Text(parameters.shaderPreset.summary)
                    .foregroundStyle(.secondary)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .lineLimit(2)
                ScrollView {
                    VStack(alignment: .leading, spacing: 8) {
                        ShaderUniformSliders(document: parameters.shaderState)
                        if parameters.shaderState.automaticUniforms.contains("time") {
                            ParameterSlider("Animation speed", value: $parameters.speed, in: 0...2, suffix: "×")
                                .help("Host playback speed; time is supplied automatically")
                        }
                        if !parameters.shaderState.automaticUniforms.isEmpty {
                            Text("Automatic: " + parameters.shaderState.automaticUniforms.joined(separator: ", "))
                                .foregroundStyle(.secondary)
                        }
                    }
                }
                .frame(height: controlHeight)
            }
            .font(.caption)
        }
    }

    private var controlHeight: CGFloat {
        let state = parameters.shaderState
        let count = state.uniforms.reduce(0) { $0 + $1.values.count } + (state.automaticUniforms.contains("time") ? 1 : 0)
        return min(220, CGFloat(count) * 64 + (state.automaticUniforms.isEmpty ? 24 : 20))
    }
}

private struct ShaderUniformSliders: View {
    @Bindable var document: ShaderDocument

    var body: some View {
        if document.uniforms.isEmpty {
            Text("No editable uniforms").foregroundStyle(.secondary)
        }
        ForEach($document.uniforms) { $uniform in
            ForEach(uniform.values.indices, id: \.self) { component in
                ParameterSlider(uniform.label(for: component), value: $uniform.values[component],
                                in: uniform.range, step: uniform.integer ? 1 : nil,
                                digits: uniform.integer ? 0 : 2)
            }
        }
    }
}
