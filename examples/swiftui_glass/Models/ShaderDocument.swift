import Foundation
import Observation

struct ShaderUniform: Identifiable, Equatable {
    var id: String { name }
    let name: String
    let type: Int
    let integer: Bool
    let count: Int
    let matrixDimension: Int
    let range: ClosedRange<Double>
    var values: [Double]

    func label(for component: Int) -> String {
        let size = values.count / count
        let base = count > 1 ? "\(name)[\(component / size)]" : name
        let index = component % size
        if matrixDimension > 0 { return "\(base)[\(index / matrixDimension)][\(index % matrixDimension)]" }
        return size > 1 ? "\(base).\(["x", "y", "z", "w"][index])" : base
    }
}

@MainActor @Observable
final class ShaderDocument {
    let code: CodeDocument
    var uniforms: [ShaderUniform] = []
    private(set) var automaticUniforms: [String] = []
    private(set) var lastGoodSource: String?

    init(path: String, source: String) { code = CodeDocument(path: path, source: source) }

    func accept(_ metadata: [[String: Any]], source: String) {
        automaticUniforms = metadata.compactMap {
            ($0["automatic"] as? Bool == true) ? $0["name"] as? String : nil
        }
        uniforms = metadata.compactMap { item in
            guard item["automatic"] as? Bool == false,
                  let name = item["name"] as? String, let type = item["type"] as? Int,
                  let integer = item["integer"] as? Bool, let count = item["count"] as? Int,
                  let dimension = item["matrixDimension"] as? Int,
                  let minimum = item["minimum"] as? Double, let maximum = item["maximum"] as? Double,
                  let defaults = item["values"] as? [Double] else { return nil }
            let previous = uniforms.first { $0.name == name && $0.type == type && $0.count == count }
            let values = previous?.values ?? defaults
            return ShaderUniform(name: name, type: type, integer: integer, count: count,
                                 matrixDimension: dimension, range: minimum...maximum,
                                 values: values.map { min(maximum, max(minimum, $0)) })
        }
        lastGoodSource = source
    }

    func reset(to source: String) {
        uniforms = []
        automaticUniforms = []
        lastGoodSource = nil
        code.reset(to: source)
    }
}
