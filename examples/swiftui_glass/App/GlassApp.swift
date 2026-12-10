import SwiftUI

@main
struct GlassApp: App {
    var body: some Scene {
        WindowGroup("MGFX · Glass Lab") {
            #if os(iOS)
            NavigationStack {
                ContentView()
                    .navigationBarTitleDisplayMode(.inline)
            }
            #else
            ContentView()
            #endif
        }
        .defaultSize(width: 1100, height: 740)
    }
}
