import SwiftUI

struct TweakPane: View {
    @Bindable var parameters: SceneParameters
    var maximumHeight: CGFloat = 600

    var body: some View {
        panel
        #if os(visionOS)
            .glassBackgroundEffect(in: .rect(cornerRadius: 24))
        #else
            .glassEffect(.regular, in: .rect(cornerRadius: 24))
        #endif
    }

    private var panel: some View {
        VStack(alignment: .leading, spacing: 16) {
            HStack {
                Label(parameters.scene.title, systemImage: "waveform.path")
                    .font(.headline)
                Spacer()
                Button("Reset", systemImage: "arrow.counterclockwise") { parameters.reset() }
                    .labelStyle(.iconOnly)
                    .help("Reset scene parameters")
            }
            if parameters.scene == .oscilloscope {
                OscilloscopePane(parameters: parameters)
            } else if parameters.scene == .paragraph {
                ParagraphPane(parameters: parameters)
            } else if parameters.scene == .stringSynth {
                StringSynthPane(parameters: parameters)
            } else if parameters.scene == .chladni {
                ChladniPane(parameters: parameters)
            } else if parameters.scene == .particles {
                ParticlePane(parameters: parameters)
            } else if parameters.scene == .sponza {
                SponzaPane(parameters: parameters)
            }
        }
        .padding(24)
        // Live trigger status and source-specific controls must not change the
        // floating pane's geometry. Only its scrollable content should reflow.
        .frame(height: (parameters.scene == .oscilloscope || parameters.scene == .sponza || parameters.scene == .particles || parameters.scene == .chladni || parameters.scene == .stringSynth) ? maximumHeight : nil)
        .controlSize(.regular)
    }
}
