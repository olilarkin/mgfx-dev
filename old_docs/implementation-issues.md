# Implementation issues from the documentation review

These findings were recorded at revision `cb8db26` and rechecked by
inspection at `69c99b2`. All of them are now fixed. The numbers in
parentheses refer to the original documentation audit.

| Finding | Fixed in |
|---------|----------|
| Node values were lost on reload (6) | #97 |
| Data race on the `VectorMeter` clipping flag (2) | #94 |
| Data race in `SpectralHistory` at ring wraparound (4) | #103 |
| Data race in `AudioDataBridge` across buffer swaps (4) | #102 |
| Widget demo lost keyboard modifiers on mouse events (26) | #100 |
| XCFramework dropped Intel slices and per-slice feature definitions (11–12) | #104 |

The fixes for the three data races have concurrent tests that pass under
ThreadSanitizer on macOS: `widget_rendering`, `spectral_history` and `audio_bridge`.
