import SwiftUI

struct CodeEditorPanel<Controls: View>: View {
    @Bindable var document: CodeDocument
    let action: String
    let reset: () -> Void
    @ViewBuilder let controls: () -> Controls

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
                Label(document.path, systemImage: "curlybraces")
                    .font(.headline.monospaced())
                Spacer(minLength: 4)
                Toggle("Live", isOn: $document.live)
                    .toggleStyle(.button)
                    .help("Apply code shortly after typing")
                    .onChange(of: document.live) { _, enabled in
                        if enabled { document.apply() }
                    }
                Button(action, systemImage: "play.fill") { document.apply() }
                    .keyboardShortcut(.return, modifiers: .command)
                Button("Reset", systemImage: "arrow.counterclockwise", action: reset)
                    .labelStyle(.iconOnly)
                    .help("Restore the selected bundled example and controls")
            }
            .controlSize(.small)
            MonacoEditor(document: document)
                .id(document.path)
                .frame(maxWidth: .infinity, maxHeight: .infinity)
                .clipShape(.rect(cornerRadius: 10))
            controls()
            ScrollView {
                Text(status)
                    .foregroundStyle(document.editorError.isEmpty && document.error.isEmpty ? Color.secondary : Color.red)
                    .font(.caption.monospaced())
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .textSelection(.enabled)
            }
            .frame(height: 48, alignment: .topLeading)
            .accessibilityLabel("Editor status")
        }
        .padding(20)
    }

    private var status: String {
        if !document.editorError.isEmpty { return document.editorError }
        if !document.error.isEmpty { return document.error }
        if !document.ready { return "Loading Monaco…" }
        return document.dirty ? "Edited · ⌘Enter to apply" : "Running in MGFX · ⌘Enter to apply"
    }
}
