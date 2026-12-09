import SwiftUI

struct JavaScriptPane: View {
    @Bindable var parameters: SceneParameters

    var body: some View {
        panel
        #if os(visionOS)
            .glassBackgroundEffect(in: .rect(cornerRadius: 24))
        #else
            .glassEffect(.regular, in: .rect(cornerRadius: 24))
        #endif
    }

    private var panel: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 12) {
                Label("ribbons.js", systemImage: "curlybraces")
                    .font(.headline.monospaced())
                Spacer(minLength: 4)
                Toggle("Live", isOn: $parameters.liveScript)
                    .toggleStyle(.button)
                    .help("Apply code shortly after typing")
                    .onChange(of: parameters.liveScript) { _, enabled in
                        if enabled { parameters.scriptRevision += 1 }
                    }
                Button("Run", systemImage: "play.fill") { parameters.scriptRevision += 1 }
                    .keyboardShortcut(.return, modifiers: .command)
                Button("Reset", systemImage: "arrow.counterclockwise") { parameters.reset() }
                    .labelStyle(.iconOnly)
                    .help("Restore the bundled JavaScript example")
            }
            .controlSize(.small)
            MonacoEditor(parameters: parameters)
                .frame(maxWidth: .infinity, maxHeight: .infinity)
                .clipShape(.rect(cornerRadius: 10))
            VStack(alignment: .leading, spacing: 4) {
                if !parameters.editorError.isEmpty {
                    Text(parameters.editorError).foregroundStyle(.red)
                } else if !parameters.scriptError.isEmpty {
                    Text(parameters.scriptError).foregroundStyle(.red)
                } else {
                    Text(parameters.editorReady
                         ? (parameters.scriptDirty ? "Edited · ⌘Enter to run" : "Running in MGFX · ⌘Enter to run")
                         : "Loading Monaco…")
                        .foregroundStyle(.secondary)
                }
            }
            .font(.caption.monospaced())
            .lineLimit(3)
            .frame(height: 48, alignment: .topLeading)
            .textSelection(.enabled)
            .help(parameters.scriptError)
        }
        .padding(20)
    }
}
