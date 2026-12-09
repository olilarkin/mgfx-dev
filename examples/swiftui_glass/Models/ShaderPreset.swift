import Foundation

enum ShaderPreset: String, CaseIterable, Identifiable {
    case flow, plasma, rings, metaballs, aurora, kaleidoscope, voronoi, tunnel, julia
    var id: Self { self }
    var title: String {
        switch self {
        case .flow: "Flow"
        case .plasma: "Plasma"
        case .rings: "Orbiting Rings"
        case .metaballs: "Metaballs"
        case .aurora: "Aurora"
        case .kaleidoscope: "Kaleidoscope"
        case .voronoi: "Voronoi Cells"
        case .tunnel: "Neon Tunnel"
        case .julia: "Julia Fractal"
        }
    }
    var summary: String {
        switch self {
        case .flow: "Warped waves with a cycling cosine palette."
        case .plasma: "Layered trigonometric turbulence and shifting colors."
        case .rings: "Glowing concentric rings following nested orbits."
        case .metaballs: "Five soft distance-field blobs merging and separating."
        case .aurora: "Layered curtains of light over a dark sky."
        case .kaleidoscope: "Rotating mirrored petals and luminous contours."
        case .voronoi: "Animated cellular regions with glowing boundaries."
        case .tunnel: "A twisting polar grid flowing toward a vanishing point."
        case .julia: "An animated complex-plane fractal with escape-time coloring."
        }
    }
    var source: String {
        guard let url = Bundle.main.url(forResource: rawValue, withExtension: "sksl", subdirectory: "shaders"),
              let code = try? String(contentsOf: url, encoding: .utf8) else {
            return "// Could not load the bundled \(rawValue).sksl preset. Rebuild the app."
        }
        return code
    }
}
