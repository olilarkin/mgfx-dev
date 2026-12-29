# Spatial audio

In JavaScript, `ResonanceAudio` places sounds around a listener wearing
headphones, in the open air or in a room with reflections and reverb. It has
the API of Google's resonance-audio web SDK.

It needs Web Audio, which the [MGFX CLI](../tools/cli/README.md) and the
browser runtime include. For other native builds that run scripts, set
`MGFX_ENABLE_LABSOUND=ON` in CMake. To support builds without it, check
`typeof ResonanceAudio !== 'undefined'`.

To hear it, put on headphones and run the
[example](../examples/js_canvas/scripts/spatial_audio.js):

```bash
./build/cli/mgfx run examples/js_canvas/scripts/spatial_audio.js
```

- [Quick start](#quick-start)
- [Listener and sources](#listener-and-sources)
- [Rooms](#rooms)
- [Binaural profiles](#binaural-profiles)
- [Browsers](#browsers)
- [Distribution](#distribution)

## Quick start

This sketch moves a tone in a circle around you.

```js
const ac = new AudioContext();
const scene = new ResonanceAudio(ac);
scene.output.connect(ac.destination);

const source = scene.createSource({position: [0, 0, -2]});
const osc = new OscillatorNode(ac, {type: 'sawtooth', frequency: 220});
osc.connect(source.input);
source.setGain(0.3);
osc.start();
ac.resume();

function draw(now) {
    const angle = now / 1000;
    source.setPosition(2 * Math.sin(angle), 0, -2 * Math.cos(angle));
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
```

Distances are in metres. As in three.js, x is right, y is up and -z is
forward. The listener starts at the origin, facing -z.

## Listener and sources

Update positions once per frame:

```js
scene.setListenerPosition(0, 0, 0);
scene.setListenerOrientation(0, 0, -1, 0, 1, 0); // Forward, then up
```

With three.js, use `scene.setListenerFromMatrix(camera.matrixWorld)` and
`source.setFromMatrix(mesh.matrixWorld)`.

Connect any audio node to `source.input`, which mixes it down to mono. These
methods control how a source is heard. `createSource()` also takes each
setting as an option, such as `{gain: 0.5, minDistance: 2}`.

| Method | Effect |
|--------|--------|
| `setGain(gain)` | Level of the source |
| `setRolloff(rolloff)` | How level falls with distance: `logarithmic` (default), `linear` or `none` |
| `setMinDistance(m)`, `setMaxDistance(m)` | Range of the rolloff. The defaults are 1 and 1000. |
| `setDirectivityPattern(alpha, sharpness)` | `alpha` is 0 for all directions, 0.5 for a cardioid and 1 for a figure of eight. `sharpness` starts at 1. |
| `setOrientation(fx, fy, fz, ux, uy, uz)` | Direction the source faces, heard only with a directivity pattern |
| `setSourceWidth(degrees)` | Angle the source spans, from 0 to 360 |
| `setOcclusion(intensity)` | 0 for a clear path, plus about 1 for each solid object in the way |
| `setNearFieldGain(gain)` | Boost when closer than 1 m, from 0 to 9 |
| `setRoomGain(gain)` | How much of the source reaches the room's reflections and reverb |

A scene has 32 sources by default. Set `maxSources` (1–256) in the
`ResonanceAudio` constructor to change that. `createSource()` throws when all
are in use, so call `source.destroy()` when a sound is no longer needed.

## Rooms

A scene has no room until you give it dimensions. Walls without a material
are transparent.

```js
scene.setRoomProperties(
    {width: 8, height: 3, depth: 6},
    {left: 'brick-bare', right: 'brick-bare', front: 'brick-bare', back: 'curtain-heavy',
     down: 'parquet-on-concrete', up: 'acoustic-ceiling-tiles'},
    {reverbGain: 0.5});

scene.setRoomProperties(); // Back to the open air
```

The room is centred on the origin unless you pass a `position` in the third
argument. That argument also takes `reflectionGain`, `reverbGain`,
`reverbTime`, which multiplies the decay time given by the materials, and
`reverbBrightness`. Above 0, `reverbBrightness` makes high frequencies decay
more slowly. See `ResonanceAudioMaterial` in the
[API declarations](../types/mgfx.d.ts) for all the materials.

## Binaural profiles

The `profile` option picks the filters that turn the scene into sound for two
ears:

```js
const scene = new ResonanceAudio(ac, {profile: 'direct'});
```

| Profile | Room in the filters | CPU |
|---------|---------------------|-----|
| `ambient` (default) | Yes | Higher |
| `reverberant` | Yes | Higher |
| `direct` | No | Lower |
| `sadie` | No | Lower |

The room in `ambient` and `reverberant` is added to the one you set with
`setRoomProperties()`. Use `direct` or `sadie` on phones, or when you want to
hear only your own room. A scene keeps its profile, so create another scene to
change it. Press P in the example to compare them.

## Browsers

The renderer loads when a script creates a scene, which is silent until then.
You can set up the scene straight away and use `ready` to find out when it can
be heard. The promise rejects if loading fails. In native builds it is already
resolved.

```js
await scene.ready;
```

Browsers also keep audio silent until the first click or key press.

## Distribution

Ship [NOTICE.txt](../NOTICE.txt) with standalone apps made by `mgfx compile`.
Web pages exported by the CLI already include the notices and the renderer's
files if one of their scripts names `ResonanceAudio`.

If you host the browser runtime yourself, put these files beside `mgfx.js`:

- `resonance_audio.wasm`
- `resonance_ambient.bin`
- `resonance_reverberant.bin`
- `resonance_audio.NOTICE.txt`
