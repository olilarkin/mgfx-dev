# Implementation issues from the documentation review

These findings were recorded at revision `cb8db26` and rechecked by
inspection at `69c99b2`. Findings fixed in between are left out. The
numbers in parentheses refer to the original documentation audit.

## Reproduced locally

**Node values are lost on reload (6).** The [node editor example](node-editor.md#quick-start)
sets a number to 42 and connects it to a watch node. With the local macOS
library, serializing, loading through `NodeRegistry::create` and serializing
again produced identical JSON, but the reloaded number was 0.
[NodeGraph serialization](../src/nodes/mgfx_node_graph.cpp#L408) omits
node-specific state. Add a way for node types to save and restore state.
Test both the node value and its output after executing the reloaded graph.

## Potential data races identified by inspection

Run concurrent producer and consumer tests under ThreadSanitizer to
check these cases. No race detector was run during the review.

- **Meter clipping (2).** [VectorMeter](../src/widgets/mgfx_controls_meters.cpp#L65)
  writes a [plain clipping flag](../include/mgfx/mgfx_controls_meters.h#L80)
  from `setValueFromAudio()`. Drawing and UI resets access the same flag.
  Test a clipping input while drawing and clearing the indicator.
- **Spectral history (4).** [pushFrame](../include/mgfx/mgfx_spectral_history.h#L51)
  writes the slot immediately after the current index. That is the first
  slot [copyToBuffer](../include/mgfx/mgfx_spectral_history.h#L91) reads.
  Protect each reader's frame storage through the copy, including wraparound.
- **Audio bridge (4).** [swapBuffers](../src/audio/mgfx_audio.cpp#L212)
  makes the previous front buffer available for writing while a reader
  can still hold a span into it. The frame counter also advances before
  the new read index is published. Test a delayed reader across swaps
  and verify that each observed frame number matches its samples.

Until storage ownership is enforced, queue completed data and perform
widget, history and bridge access on one thread. See [Audio visualization](audio_visualization.md).

## Other behavior identified by inspection

- **Mouse modifiers (26).** The [widget demo](../examples/widgets/widget_demo.cpp#L541)
  reads the keyboard member of the event union during mouse down and up,
  and drops modifiers on motion. Track modifier state from key events
  and test a modified drag, including loss of focus.

## Build discrepancies

- **Apple packaging (11–12).** [Packaging](../scripts/build-xcframework.sh#L377)
  strips Intel slices from fat archives. The [checker](../scripts/check-xcframework.sh#L54)
  only links arm64. If universal support is intended, preserve and test
  each architecture. Export per-slice feature definitions so consumers
  match the [conditional Config layout](../include/mgfx/mgfx_types.h#L131).
