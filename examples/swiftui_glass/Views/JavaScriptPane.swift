import SwiftUI

struct JavaScriptPane: View {
    let parameters: SceneParameters

    var body: some View {
        CodeEditorPanel(document: parameters.script, action: "Run", reset: { parameters.reset() }) {
            EmptyView()
        }
    }
}
