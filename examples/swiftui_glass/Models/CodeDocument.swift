import Foundation
import Observation

@MainActor @Observable
final class CodeDocument {
    let path: String
    var source: String
    private(set) var submittedSource: String
    private(set) var revision = 0
    private(set) var contentRevision = 0
    var appliedRevision = -1
    var ready = false
    var dirty = false
    var live = true
    var error = ""
    var editorError = ""

    init(path: String, source: String) {
        self.path = path
        self.source = source
        self.submittedSource = source
    }

    func apply() {
        submittedSource = source
        revision += 1
    }

    func reset(to source: String) {
        self.source = source
        contentRevision += 1
        apply()
        dirty = false
    }
}
