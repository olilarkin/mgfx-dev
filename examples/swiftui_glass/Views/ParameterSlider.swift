import SwiftUI

// Native slider with an aligned value readout and a generous tracking target.
struct ParameterSlider: View {
    let title: String
    @Binding var value: Double
    let range: ClosedRange<Double>
    var step: Double? = nil
    var suffix = ""
    var digits = 2

    init(_ title: String, value: Binding<Double>, in range: ClosedRange<Double>,
         step: Double? = nil, suffix: String = "", digits: Int = 2) {
        self.title = title
        self._value = value
        self.range = range
        self.step = step
        self.suffix = suffix
        self.digits = digits
    }

    init(_ title: String, value: Binding<Float>, in range: ClosedRange<Double>,
         step: Double? = nil, suffix: String = "", digits: Int = 2) {
        self.init(title, value: Binding(get: { Double(value.wrappedValue) },
                                       set: { value.wrappedValue = Float($0) }),
                  in: range, step: step, suffix: suffix, digits: digits)
    }

    init(_ title: String, value: Binding<Int32>, in range: ClosedRange<Double>, step: Double = 1) {
        self.init(title, value: Binding(get: { Double(value.wrappedValue) },
                                       set: { value.wrappedValue = Int32($0.rounded()) }),
                  in: range, step: step, digits: 0)
    }

    var body: some View {
        VStack(spacing: 6) {
            HStack {
                Text(title)
                Spacer()
                Text(value.formatted(.number.precision(.fractionLength(digits))) + suffix)
                    .monospacedDigit()
                    .foregroundStyle(.secondary)
            }
            if let step {
                Slider(value: $value, in: range, step: step) { Text(title) }
                    .labelsHidden()
            } else {
                Slider(value: $value, in: range) { Text(title) }
                    .labelsHidden()
            }
        }
        .controlSize(.large)
        .frame(minHeight: 56)
    }
}
