import SwiftUI

struct ParagraphPane: View {
    @Bindable var parameters: SceneParameters

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            Picker("Page", selection: $parameters.paragraphPage) {
                ForEach(SceneParameters.paragraphPages.indices, id: \.self) { index in
                    Text(SceneParameters.paragraphPages[index]).tag(Int32(index))
                }
            }
            .onChange(of: parameters.paragraphPage) { parameters.paragraphScroll = 0 }
            ParameterSlider("Scroll", value: $parameters.paragraphScroll, in: 0...1)
            Text("Scroll the canvas to read longer pages. Use Left and Right arrows to change pages. Hide controls with ⌘⌥I for an unobstructed view.")
                .font(.caption)
                .foregroundStyle(.secondary)
        }
    }
}
