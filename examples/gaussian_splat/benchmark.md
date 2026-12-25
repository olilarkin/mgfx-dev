# Gaussian depth sorting on Apple M5 Max

On the 116,374-splat millipede scan, the GPU sorter cut sort time from
0.632 to 0.117 ms per frame. Including drawing, the median fell from 0.671
to 0.546 ms. At one million synthetic splats, sorting and drawing together
took 3.229 ms per frame on the GPU path and 5.238 ms on the CPU path.

## Results

MGFX Release build on macOS 27.3, Apple M5 Max, Dawn WebGPU, 960 × 720
physical pixels. Times are median milliseconds per frame. Speedups divide
CPU time by GPU time. Both paths use the same GPU renderer.

| Splats | CPU sort | GPU sort | Sort speedup | CPU sort + draw | GPU sort + draw | Combined speedup |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 4,099 | 0.0256 | 0.1272 | 0.20× | 0.0433 | 0.1358 | 0.32× |
| 16,384 | 0.0768 | 0.0855 | 0.90× | 0.0832 | 0.1050 | 0.79× |
| 32,768 | 0.1522 | 0.0774 | 1.97× | 0.1587 | 0.1403 | 1.13× |
| 65,536 | 0.2859 | 0.0968 | 2.95× | 0.2978 | 0.2558 | 1.16× |
| 116,374 (scan) | 0.6317 | 0.1165 | 5.42× | 0.6709 | 0.5462 | 1.23× |
| 262,147 | 1.1134 | 0.1408 | 7.91× | 1.1426 | 0.7262 | 1.57× |
| 500,000 | 2.3071 | 0.2519 | 9.16× | 2.3888 | 1.4379 | 1.66× |
| 1,000,000 | 5.0843 | 0.4861 | 10.46× | 5.2378 | 3.2293 | 1.62× |

The CPU wins on small clouds because GPU dispatch has a fixed cost. The
first measured win for the GPU was at 32,768 splats. Automatic selection
uses a conservative threshold of 65,536. Other hardware and scenes can
shift this crossover. Both paths reuse the order on a stationary view.

## Method

The native viewer renders offscreen. Each backend gets six warmup frames
and five timed batches of 72 views around a full orbit at 28° pitch. The
first backend alternates each batch. Every frame changes direction. The
benchmark waits for queue completion at batch boundaries, allowing CPU
and GPU work to overlap within each batch. These are throughput measurements.
Individual frame latency and display refresh rate are outside this test.

Sort time includes computing keys, stable 32-bit radix sorting and making
indices available to the renderer, including uploading CPU results. The
combined test measures sorting and drawing together in a separate run.
Loading, pipeline creation, camera matrix calculation, index readback and
presentation are excluded. Generated clouds use a fixed seed and quantized
coordinates. The scan is [Millipede by Fabian Plum](https://superspl.at/scene/3d5482d4)
([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)), from the Three.js
examples. No scan data is bundled.

Before timing, every index matched for +Z, −Z, +X and an all-tied view
at each size. The check also validates descending depth and source order
within ties. Separately, CPU and GPU screenshots of the scan matched at
all 691,200 pixels for yaw angles of 0°, 60° and 125° at 28° pitch.

## Reproduce

From the repository root, after building the example, use the path to your
local Three.js checkout. On the test display a 480 × 360 logical window gave
960 × 720 pixels. Adjust the dimensions to match the reported pixel size.

```sh
viewer=./build/release/gaussian_splat_demo
"$viewer" --compare-sorts --width 480 --height 360 --frames 72 \
    --model ../three.js/examples/models/splat/millipede.splat
for count in 4099 16384 32768 65536 262147 500000 1000000; do
    "$viewer" --compare-sorts --width 480 --height 360 --frames 72 --count "$count"
done
```
