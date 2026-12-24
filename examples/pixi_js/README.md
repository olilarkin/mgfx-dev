# Starwake

Steer a little boat through a shower of stars. Catch 20 stars before three
mines hit the hull. The game speeds up as you collect stars.

From the MGFX repository root, build the CLI and install the pinned PixiJS
8.24.0 package.

```sh
make cli
npm ci --prefix examples/pixi_js
./build/cli/mgfx run examples/pixi_js/main.js --width 960 --height 600
```

Press **Space** or click to sail, resume or play again. Move the mouse or
hold **←** or **→** to steer. Press **P** to pause or resume and **M** to
mute or unmute. The mute setting carries over to the next round.

On the first interaction, [sound.js](sound.js) creates a Web Audio graph
with oscillators, filtered noise and a master gain. Pickups, mine hits and
splashes pan to where the object landed. The game schedules effects on
`AudioContext.currentTime` and reuses the nodes for each round. All effects
are synthesized at runtime.

With a standard `make release` build you can also run
`./build/release/js_canvas_demo examples/pixi_js/main.js`. Enable
`-DMGFX_ENABLE_LABSOUND=ON` in CMake for Web Audio in this host. The CLI
enables it by default. Check `features.webAudio` in `mgfx capabilities --json`.
The game runs silently in the raster renderer and builds without Web Audio.
WebGL is optional.

[main.js](main.js) uses Pixi's `Application`, `Assets`, sprites, graphics,
ticker and pointer events. The coast and [sprite atlas](art/fleet.json)
are local assets. [game.js](game.js) handles steering, collisions and round
state independently of rendering. See the [PixiJS guide](../../tools/cli/README.md#pixijs)
for renderer options and supported imports.

## Package the game

```sh
./build/cli/mgfx compile examples/pixi_js/main.js --root examples/pixi_js --include examples/pixi_js/art -o build/Starwake
./build/Starwake
```

The executable includes PixiJS, the game and the artwork. Add `--bundle-only`
and use `-o build/Starwake.bundle` to produce a bundle for `mgfx run`.

## Tests

```sh
npm test --prefix examples/pixi_js
npm run test:render --prefix examples/pixi_js
npm run test:gpu --prefix examples/pixi_js
```

- `test` checks game rules with Node.js alone.
- `test:render` uses the CLI's display-free raster renderer to check the
  title and replay a round start and a steering command.
- `test:gpu` runs the replay plus native checks for atlas loading, text,
  graphics, ticker timing, pointer coordinates, renderer teardown,
  TypeScript and packaging.
  It needs WebGPU and esbuild. It checks WebGL when the CLI has ANGLE.
  With Web Audio enabled it also checks stereo placement, mute and output
  levels by recording to a temporary file through SDL's disk driver.

The native tests use `build/cli/mgfx` by default. Set `MGFX_CLI` to the
absolute path of another build to test it.
