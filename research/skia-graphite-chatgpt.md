Using Skia Graphite with WebGPU (Dawn) in C++

Across Platforms

Introduction

Skia Graphite is Skia’s new GPU rendering backend designed for modern graphics APIs (Metal, Vulkan,

Direct3D   12,   etc.)   and   multi-threaded   rendering.   Unlike   the   older   Ganesh   backend   (built   around

OpenGL), Graphite uses Google’s Dawn (WebGPU) as an abstraction layer to target multiple GPU APIs

with one code path

1

. This means a single Graphite codebase can run on Windows (via D3D12 or

Vulkan through Dawn), macOS (Metal via Dawn), Linux (Vulkan via Dawn), and even the web (via the

WebGPU API in browsers). Chrome has already integrated Graphite on some platforms (e.g. Apple M1

Macs) to achieve performance gains

2

. Graphite’s forward-looking design enables features like depth-

buffer assisted 2D rendering and multi-threaded command recording, making it a promising future

replacement for Ganesh.

In this report, we focus on how to set up and use Skia’s Graphite API to render into a WebGPU context

using Dawn. We will cover building/configuration steps, creating a Graphite context from an existing

WebGPU device, and drawing into WebGPU textures (such as swap chain images) using Skia in C++.

We’ll   also   highlight   real-world   usage   (e.g.   React   Native   Skia)   and   discuss   the   current   status   and

limitations of this integration.

Building Skia with Graphite WebGPU Support

To use Graphite’s WebGPU/Dawn backend, you need a Skia build that includes Graphite and Dawn. By

default (as of late 2023/2024), Graphite may be experimental and not enabled in all prebuilt binaries, so

you might need to build Skia from source with the proper flags. In Skia’s GN build system, you should

ensure  Dawn is enabled  and Graphite is not disabled. Skia will fetch and build Dawn as a third-party

.   For   example,   React   Native   Skia   enables
dependency   (requiring   CMake   3.30+   for   Dawn’s   build)
Graphite by setting an environment flag ( SK_GRAPHITE=1 ) before building Skia, which triggers the GN

3

flags to include Graphite support

4

.

When configuring the build via GN arguments, you might use flags such as:
-  skia_enable_graphite = true  (enables the Graphite backend)
-  skia_use_dawn = true  (ensure Dawn is included for WebGPU)

Note:  Building   with   WebGPU   Graphite   will   typically   disable   the   older   Ganesh   GPU

backend   for   Web   (Ganesh   had   an   experimental   Dawn   backend   which   has   since   been

5

removed
. Ensure
). The build scripts will use Graphite when WebGPU is requested
you run  tools/git-sync-deps  to fetch Dawn and other dependencies, then generate

6

the build with GN. Skia’s documentation notes that most developers should build with
is_official_build=true  for an optimized binary

.

7

After building, you will have Skia libraries that include Graphite. You’ll need to link against Dawn as well

(which Skia builds or you provide). On application startup, you may also need to initialize Dawn’s proc

1

table (using   dawnProcSetProcs(...) ) so that WebGPU calls are routed correctly – Skia’s test code

does this with Dawn’s C API before creating a device

8

9

.

Initializing a Graphite Context with Dawn (WebGPU)

The first step to use Skia Graphite with WebGPU is to create a Graphite GPU context that is backed by a
Dawn WebGPU device. In practice, this means obtaining a   WGPUDevice   (and its queue) from Dawn

and handing it to Skia.

1.   Create   or   obtain   a   WebGPU   Device   and   Queue :  If   your   application   already   has   a   WebGPU
context (for example, using Dawn’s C++ API or the browser’s WebGPU), you will have a  wgpu::Device
(or  WGPUDevice  handle) and a command queue. For a native C++ app, you can use Dawn’s native API

to   create   a   device   for   a   chosen   backend.   For   example,   Skia’s   test   context   uses   Dawn’s
dawn::native::Instance   to discover adapters and pick one (e.g., the first discrete GPU, skipping
D3D11), then calls  adapter.CreateDevice()  to get a WGPUDevice
. You would also retrieve
the default  WGPUQueue  via  device.GetQueue() . Ensure any required WebGPU features (like depth

10

11

clip   control,   etc.)   are   enabled   on   the   device   if   needed   by   Skia   (the   tests   request
FeatureName::DepthClipControl  on device creation)

12

.

  Fill

2.
  a   struct
skgpu::graphite::DawnBackendContext   to   hold   the   WebGPU   handles.   You   populate   it   with   at

  Skia’s   Dawn   backend   context:

Skia   provides

  out

least:

skgpu::graphite::DawnBackendContext backendContext;

backendContext.fDevice = myWGPUDevice;

backendContext.fQueue = myWGPUQueue;

This structure may also have fields for Dawn swapchain surfaces or other advanced settings (depending

on Skia version), but for basic usage the device and queue are key. Skia does not take ownership of the

device/queue – they must remain valid for the lifetime of the Skia context.

3. Create the Graphite  Context : With the backendContext ready, you can create Skia’s GPU context
by calling  skgpu::graphite::ContextFactory::MakeDawn(...) . For example:

skgpu::graphite::ContextOptions options;

// (can tweak options

like disabling MSAA, etc.)

auto skiaContext = skgpu::graphite::ContextFactory::MakeDawn(backendContext,

options);

Internally, this will initialize Skia’s Graphite to use the provided Dawn device/queue. In the Skia source,

the test context does essentially these steps

13

14

:

// (Pseudo-code based on Skia's DawnTestContext)

skgpu::graphite::DawnBackendContext ctxInfo;

ctxInfo.fDevice = device;

ctxInfo.fQueue = device.GetQueue();

skgpu::graphite::ContextOptions options;

2

auto graphiteContext = skgpu::graphite::ContextFactory::MakeDawn(ctxInfo,

options);

this

an
is
Once
std::unique_ptr<skgpu::graphite::Context> ), Graphite is ready to use. The Graphite context
plays   a   role   similar   to   Ganesh’s   GrDirectContext :   it   manages   GPU   resources,   recordings,   and

  graphiteContext

created

returns

(it

submissions for Skia.

4. (Optional) Dawn event loop integration:  If you are in a Web environment or using Dawn in an

asynchronous mode, be mindful that WebGPU operations are normally asynchronous. Skia’s Graphite

can function in a  non-yielding mode  (synchronous) if you do not provide a “tick” callback, but with

some   restrictions.   For   example,   if   running   in   WebAssembly   without   Emscripten   Asyncify,   you   must

ensure all GPU work is finished before destroying the context (since Graphite can’t automatically yield to

15

wait)
. In a browser, you’d typically rely on the browser’s present loop. For native apps, you may call
dawn::native::Instance::ProcessEvents()   periodically   or   handle   device   loss   callbacks   as

needed. For most desktop cases, Graphite with Dawn behaves like any other API (Metal/Vulkan) once

the context is created.

Rendering into a WebGPU Texture with Skia Graphite

With a Graphite context backed by a WebGPU device, you can render Skia content into textures from

that device. A common scenario is drawing directly into a  swap chain image  (the WebGPU canvas/

WebSurface) or into an off-screen WebGPU texture that you later use in your rendering pipeline. Skia

Graphite provides API to wrap existing GPU textures or to create its own. The high-level workflow is:

1.

Obtain   a   target   texture:  e.g.,   the   current   swap   chain   frame   ( WGPUTexture )   from   your
WebGPU context, or create an offscreen  WGPUTexture  (color attachment). Ensure the texture
is suitable for rendering (e.g., has   TextureUsage::RenderAttachment ). In WebGPU, swap

chain textures are typically configured with BGRA8 or RGBA8 format and render usage.

2.

Wrap   the   texture
Graphite   defines   a
skgpu::graphite::BackendTexture  class to hold references to API-specific texture objects.
For   Dawn/WebGPU,   you   can   construct   a   BackendTexture   directly   from   a   WGPUTexture

  BackendTexture :

in   a   Skia

handle:

WGPUTexture swapChainTex = ... ;

// acquired from WebGPU

swap chain

skgpu::graphite::BackendTexture skiaTex(swapChainTex);

This constructor will query the texture’s properties (format, size) to create a compatible Skia

16

. Important: The  BackendTexture does not call retain/release on your

texture info
WGPUTexture; you must keep it alive while Skia is using it. However, any Skia  SkSurface  or
SkImage  created from it will retain and release the underlying texture appropriately

. In

17

practice, that means you should not destroy or reuse the WebGPU texture until Skia’s drawing is

done and the SkSurface is released.

3.

Create an Skia  SkSurface  for rendering: Using the  BackendTexture , instruct Skia to treat
it as a render target. Graphite provides  SkSurfaces::WrapBackendTexture  for this. You also

3

need a Recorder – Graphite’s recording context for commands (each Recorder corresponds to a

command list timeline). Typically you obtain one from the Context:

auto recorder = skiaContext->makeRecorder();

SkColorType ct = kRGBA_8888_SkColorType;

// or kBGRA_8888_SkColorType

depending on your texture format

sk_sp<SkSurface> skSurface = SkSurfaces::WrapBackendTexture(

recorder.get(), skiaTex, ct, /*colorSpace=*/nullptr, /

*surfaceProps=*/nullptr);

This returns a managed  SkSurface  pointing to the provided texture, if all is compatible. Under

the hood, Skia will create a render target view for the WGPUTexture. The color type must match
the texture format (e.g., use  kBGRA_8888_SkColorType  if the swap chain is BGRA8). If the
texture isn’t renderable or formats mismatch,  WrapBackendTexture  will return  nullptr
. (Skia’s test ensures the texture’s  Renderable  flag is true in its  TextureInfo ; a non-

19

18

renderable texture cannot be wrapped into a surface

20

.)

Example: In a Graphite unit test, they allocate a GPU texture and wrap it:

TextureInfo info = caps-

>getDefaultSampledTextureInfo(kRGBA_8888_SkColorType, ... ,

Renderable::kYes);

BackendTexture tex = recorder->createBackendTexture({width, height}, info);

auto surface = SkSurfaces::WrapBackendTexture(recorder.get(), tex,

kRGBA_8888_SkColorType, nullptr, nullptr);

REPORTER_ASSERT(surface);

// ensure surface was created

21

. This pattern would be similar for an external texture except you use the

BackendTexture(WGPUTexture)  constructor instead of  createBackendTexture() .

1.

Draw using Skia as usual: Once you have a valid  SkSurface , you can obtain its  SkCanvas

and issue any Skia draw calls (paint text, shapes, images, etc.). For example:

SkCanvas* canvas = skSurface->getCanvas();

canvas->clear(SK_ColorBLACK);

canvas->drawRect(SkRect::MakeWH(100,100), SkPaint());

// draw something

These calls record drawing commands into the Recorder’s command buffer. Note that Graphite

defers a lot of GPU work – the draws go into a recording, but not yet executed on the GPU.

2.

Submit the work to the GPU: In Graphite, rendering is finalized in two steps: snap and submit.

When you are done drawing (for a frame), you finalize the Recorder:

std::unique_ptr<skgpu::graphite::Recording> recording = recorder-

>snap();

4

This “snaps” the recorded commands into an immutable  Recording  object. (After snapping,

the Recorder can be reused for new recordings if needed.) Next, hand this Recording to the

Context and submit it:

skiaContext->insertRecording({recording.get(), 1});

// insert into GPU

queue

skiaContext->submit();

(equiv. to queue submit)

// submit to GPU

Calling  insertRecording()  converts the generic command buffer into backend-specific GPU
commands (e.g., building a  WGPUCommandBuffer )
work on the device (like a  wgpuQueueSubmit )

. After  submit() , the GPU will execute the

, and  submit()  actually queues the

22

23

draws and rasterize into the texture. These calls roughly correspond to what
SkSurface.flush()  did in Ganesh, but broken out for multithreading flexibility.

3.

Present or use the rendered texture: If you drew into a swap chain texture, you must present it

to   the   screen.   In   a   WebGPU   context,   this   usually   means   calling   something   like
swapChain.Present()  or in browser API the texture is implicitly presented at the end of the
frame. (With Dawn, if using the older swapchain API, you’d call  wgpuSwapChainPresent ; with

the   newer   surface   API,   the   presentation   occurs   when   the   frame   is   ended/next   frame   is

requested.) Ensure you call present  after  submitting the Skia work. If you rendered to an off-

screen texture, you can now use that texture in other WebGPU operations (e.g. as a sampled

texture in a shader).

C++ Example (putting it together):  Below is a simplified example of drawing a Skia rectangle into a

WebGPU swap chain texture:

// Acquire a swap chain texture from WebGPU (platform-specific)

wgpu::Texture frameTex = swapChain.GetCurrentTexture();

WGPUTexture wgpuTex = frameTex.Get();

// get raw handle for Skia

// Setup Skia Graphite context (assuming device, queue from elsewhere)

skgpu::graphite::DawnBackendContext ctxInfo = { device.Get(), queue.Get() };

auto graphiteContext = skgpu::graphite::ContextFactory::MakeDawn(ctxInfo,

{});

// Create a Recorder and wrap the swap chain texture in an SkSurface

auto recorder = graphiteContext->makeRecorder();

skgpu::graphite::BackendTexture backendTex(wgpuTex);

SkColorType surfaceColorType = kBGRA_8888_SkColorType;

// e.g., swap chain

in BGRA8

sk_sp<SkSurface> surface = SkSurfaces::WrapBackendTexture(

recorder.get(), backendTex, surfaceColorType, nullptr, nullptr);

if (!surface) { /* handle error – incompatible texture */ }

SkCanvas* canvas = surface->getCanvas();

canvas->clear(SK_ColorCYAN);

SkPaint paint;

paint.setColor(SK_ColorRED);

// draw operations

5

canvas->drawCircle(50, 50, 40, paint);

// Finalize and submit drawing

std::unique_ptr<skgpu::graphite::Recording> recording = recorder->snap();

graphiteContext->insertRecording({recording.get(), 1});

graphiteContext->submit();

// Present the frame (WebGPU)

swapChain.Present();

In this snippet, Skia draws a red circle on a cyan background into the WebGPU frame. The code assumes

the   swap   chain   was   configured   with   BGRA8   format;   for   RGBA   formats   you’d   use
kRGBA_8888_SkColorType . The  BackendTexture  and  SkSurface  wrapping ensure Skia’s draws

land in the WebGPU texture. Notice we did not explicitly create or manage any GPU command encoders
– Graphite handled that via  insertRecording()/submit()  using Dawn under the hood.

Memory   and   ownership   considerations:  The   SkSurface   retains   the   texture   until   it   goes   out   of
scope, so it’s safe to let the local  frameTex  and  backendTex  go out of scope after submission – Skia

will keep the texture alive through the GPU work. According to Skia docs, “any SkImage or SkSurface that
wraps   the   BackendTexture   will   retain   and   release   the   WGPUTexture”
.   Just   ensure   the   Graphite
Context  is not destroyed until all work is done (and on web, ensure the GPU device isn’t lost). If you

17

need to reuse the texture in the next frame, you would typically release the SkSurface and create a new

one for the new swap chain frame (or reuse the Recorder with a new texture).

Cross-Platform and Real-World Usage

One of the major benefits of using Dawn (WebGPU) with Skia Graphite is portable GPU code. Your C++

code does not need to change for different platforms – Dawn will abstract Direct3D12, Metal, Vulkan,

etc. For example, on Windows the above setup will end up using D3D12 under the hood (if Dawn selects

that backend), on macOS it will use Metal, and on Linux likely Vulkan. Chrome’s team explicitly chose

Dawn for Graphite to  “leverage Dawn's mature, well-tested native backends instead of implementing them

from   scratch”

1

.   This   reduces   Skia’s   maintenance   burden   and   gives   developers   a   consistent   API

(WebGPU) to target.

React Native Skia (RNSkia) is a real-world project embracing this approach. The RNSkia team has been

experimenting with Graphite to drive Skia rendering via WebGPU on both mobile and web. In mid-2025

they announced a  WebGPU backend for React Native  and a flag to enable Skia Graphite

24

. With

Graphite, they demonstrated mixing Skia’s 2D rendering with Three.js 3D content running on WebGPU,

using   shared   textures   between   Skia   and   the   GPU   shaders

25

.   This   bidirectional   integration   (using

WebGPU   textures   in   Skia   and   vice   versa)   is   possible   because   Graphite   speaks   the   same

“language”   (WebGPU)   as   the   rest   of   the   app’s   GPU   code.   In   RNSkia’s   case,   enabling   Graphite
( SK_GRAPHITE=1   build) automatically switches Skia’s drawing to use Dawn, on top of React Native’s

cross-platform WebGPU implementation

4

.

Another example is Chrome on the web: while CanvasKit (the WebAssembly build of Skia) historically

used   WebGL,   there   is   ongoing   work   to   support   WebGPU   via   Graphite.   As   of   mid-2025,   this   is   still

experimental – a Skia engineer noted “we have not updated CanvasKit to support Graphite yet, though it

should   be   possible   to   build   Graphite   with   WASM   and   link   it   to   the   browser-provided   WebGPU”

26

.

Enthusiasts  have  tried  building  CanvasKit  with  WebGPU,  but  ran  into  missing  API  calls  because  the

6

integration   was   incomplete

27

28

.   The   Skia   team   is   actively   developing   this,   and   future   CanvasKit

versions will likely allow opting into WebGPU (Graphite) for faster web canvas performance.

Outside of those, any C++ application can use this setup to render UI or 2D graphics with Skia while

doing GPU compute or 3D with WebGPU. For instance, you could use Skia Graphite for text and vector

graphics in an ImGui-like overlay while using Dawn for your game’s 3D engine – both sharing the same
WGPUDevice . Just be careful to coordinate GPU work (e.g., insert a WebGPU fence or flush after Skia

submits if you need to ensure ordering with your own command encoder work).

Current Status and Limitations

Skia Graphite is cutting-edge technology and its WebGPU integration is still maturing. Here are some

important status notes and limitations as of late 2023–2025:

•

API Completeness: Graphite does not yet support every feature that Ganesh did. Many of Skia’s

APIs are available (most draw operations, shaders, images, etc.), but some advanced or niche

features may be missing or work-in-progress. For example, Skia’s “immediate mode” APIs like
SkSurface::flush()   behave   differently   (Graphite   requires   the   explicit   recording/submit
process). Also, interoperability APIs like getting an   SkImage   snapshot from an   SkSurface
have changed: in Graphite,   SkSurface::asImage()   can either share or copy the surface’s

content based on new flags, since there is no implicit copy-on-write for surfaces

29

30

.

•

Performance: Graphite is designed for better overall performance (multithreading, fewer shader

compilations,   etc.),   but   some   overheads   exist.   For   example,   Graphite   currently   relies   on

multisample anti-aliasing (MSAA) for path rendering and always allocates a depth buffer (for 2D

occlusion and clipping). On certain backends, this can use significant extra memory. One user

noted that drawing into an 8000×8000 surface on D3D12 allocated ~1.7 GB of GPU memory

where Metal used far less

31

32

. The Skia team explained this is due to large MSAA color and

depth   attachments   on   D3D   (which   lacks   memoryless   textures),   and   they   are   exploring

optimizations

32

. In general, Metal and Vulkan backends are more battle-tested; Dawn’s D3D12

backend may have some performance cliffs or unoptimized paths (in 2025 Chrome was actually

using   Dawn’s   D3D11   on   Windows   in   some   cases   because   it   was   more   stable).   Expect

improvements in future releases as Graphite in Chrome expands to more platforms.

•

WebGPU on Web (WASM) constraints: When running Graphite in a browser via WebAssembly,

the asynchronous nature of WebGPU poses challenges. If Emscripten’s WebGPU bindings are

used,   many   calls   (like   buffer   mapping)   are   async,   which   doesn’t   mesh   cleanly   with   Skia’s

historically synchronous API. The current solution is to run Graphite in a non-yielding mode

15

,

which   prohibits
Context::submit(SyncToCpu::Yes)

  certain   operations.

  For

instance,

  you   cannot

  use

(i.e.,   wait   for   completion)   because   there’s   no

mechanism to yield to the browser’s event loop – doing so would freeze the thread. Additionally,

the client must ensure the GPU work is done before destroying the context, since Graphite can’t

automatically wait on destruction if it can’t yield

33

. These restrictions will be lifted once better

scheduling or promise-based submission is integrated. In simpler terms: Graphite on the web

is experimental – CanvasKit with WebGPU is not officially released yet

26

, and anyone using it

should be prepared for manual pump of the event loop or using Asyncify (with a performance

hit). This will improve as WebGPU and Skia evolve.

•

Integration with existing GPU workflows: When sharing a WebGPU device between Skia and

other   code,   you   must   coordinate   work   to   avoid   conflicts.   Dawn/WebGPU   doesn’t   allow   two

7

command encoders recording to the same texture at the exact same time, for example. The

typical approach is to let Skia finish and submit its commands, then use the texture in your own

GPU   work   (or   vice   versa).   WebGPU’s   synchronization   (resource   usage   tracking   and   implicit

barriers) should handle hazards if commands are on the same queue, but it’s wise to structure

rendering in passes (e.g., have Skia render UI after your 3D scene, or render to an offscreen and

sample it). Also note that Skia Graphite currently doesn’t expose direct hooks to insert your own

WebGPU command encoders into its recording, so mixing at the command-buffer level is not

trivial – you’ll be alternating usage rather than truly simultaneous drawing into one render pass.

•

Debugging   and   tooling:  Because   Graphite   uses   Dawn,   you   can   take   advantage   of   Dawn’s

debugging layers and validations. Dawn will perform WebGPU API validation by default (unless
you   toggle   it   off   as   the   test   did   with   "skip_validation"   toggle

).   If   something   goes

34

wrong, Dawn’s error callbacks (which Skia sets up) will fire – for example, Skia’s sample code sets

an error callback to log messages

35

. You can also use graphics debuggers compatible with

D3D/Metal/Vulkan   by   capturing   at   the   native   level   (since   Dawn   translates   WebGPU   to   those

APIs). This can help diagnose issues with how Skia commands were translated. Just remember

that you’re effectively dealing with an extra abstraction layer (WebGPU), so errors might refer to

Dawn or SPIR-V/WGSL shader issues if any.

In summary, Skia Graphite with WebGPU/Dawn is an exciting, cross-platform solution that unifies

2D and 3D rendering. It allows Skia’s high-quality 2D drawing to plug directly into modern GPU pipelines

across desktop, mobile, and web. The setup involves creating a Graphite context from a Dawn WebGPU

device, and using Graphite’s Recorder/Surface API to draw into WebGPU textures. While still evolving,

this   integration   is   already   powering   real   applications   (Chrome’s   rendering   on   Mac,   React   Native’s

experiments, etc.), and its capabilities will only grow as Graphite matures. Developers should keep an

eye on Skia release notes and CanvasKit updates for the latest improvements. With careful handling of

the current limitations, you can start leveraging Skia’s rendering in any WebGPU-enabled application

today – enjoying portable graphics and the performance benefits of modern GPU APIs.

References and Further Reading

•

Chromium Blog: Introducing Skia Graphite: Chrome’s rasterization backend for the future –

Chromium Graphics Team (Jul 2025). Explains why Graphite was created and how it uses Dawn

across Metal/Vulkan/D3D

1

.

•

Shopify Engineering: The Future of React Native Graphics: WebGPU, Skia, and Beyond (Jun 2025).

Describes React Native’s WebGPU integration and mentions Graphite support in RN Skia

24

25

.

•

Skia Source – Graphite Dawn Context: Skia’s implementation of a Dawn-backed Graphite
context (in  tools/graphite/dawn/ ). Shows setting up  DawnBackendContext  with

WGPUDevice and creating the context

13

14

.

•

Skia Source – Graphite BackendTexture and Surface: Skia tests demonstrating wrapping a
Dawn texture in an  SkSurface

 and the requirements (renderable format, matching color

21

type)

20

. Also  BackendTexture  docs on using  WGPUTexture  vs  WGPUTextureView

17

36

.

•

Skia Discuss Groups: Various threads on Graphite. E.g., Performance question on Graphite Dawn

backend – discusses D3D12 memory and performance issues

32

. And CanvasKit WebGPU build

issues – confirms WebGPU/Graphite integration in CanvasKit is a WIP

26

.

1

2

Chromium Blog: Introducing Skia Graphite: Chrome's rasterization backend for the future

https://blog.chromium.org/2025/07/introducing-skia-graphite-chromes.html

8

3

7

How to build Skia | Skia

https://skia.org/docs/user/build/

4

GitHub - Shopify/react-native-skia: High-performance React Native Graphics using Skia

https://github.com/Shopify/react-native-skia

5

RELEASE_NOTES.md - aosp-mirror/platform_external_skia - GitHub

https://github.com/aosp-mirror/platform_external_skia/blob/main/RELEASE_NOTES.md

6

27

Canvaskit doesn't build for webgpu

https://groups.google.com/g/skia-discuss/c/zwgonSRbmkQ

8

9

10

11

12

13

14

34

35

tools/graphite/dawn/DawnTestContext.cpp - skia - Git at Google

https://skia.googlesource.com/skia/+/a453fed07c91/tools/graphite/dawn/DawnTestContext.cpp?

autodive=0%2F%2F%2F%2F%2F

15

33

gfx/skia/skia/include/gpu/graphite/dawn - mozsearch

https://searchfox.org/firefox-main/source/gfx/skia/skia/include/gpu/graphite/dawn

16

17

36

include/gpu/graphite/BackendTexture.h - skia - Git at Google

https://skia.googlesource.com/skia/+/d78564aad21d/include/gpu/graphite/BackendTexture.h

18

19

20

21

tests/graphite/BackendTextureTest.cpp - skia - Git at Google

https://skia.googlesource.com/skia/+/786d3a4bb792/tests/graphite/BackendTextureTest.cpp

22

23

How is the division of work between snap() and insertRecording() in graphite with vulkan?

https://groups.google.com/g/skia-discuss/c/4C4fuYBwqio

24

25

The Future of React Native Graphics: WebGPU, Skia, and Beyond (2025) - Shopify

https://shopify.engineering/webgpu-skia-web-graphics

26

28

Help building skia/canvaskit for webgpu

https://groups.google.com/g/skia-discuss/c/LNxndMgsyDk

29

30

gfx/skia/skia/include/gpu/graphite - mozsearch

https://searchfox.org/firefox-main/source/gfx/skia/skia/include/gpu/graphite

31

32

Performance question on Graphite Dawn backend with D3D12

https://groups.google.com/g/skia-discuss/c/FDWdJ-uWv08

9


