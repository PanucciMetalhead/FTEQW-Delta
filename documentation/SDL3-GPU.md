# SDL3 GPU renderer

This page documents the native SDL3 GPU renderer in **FTEQW Delta**.

This local fork starts from FTEQW commit `f937b9d88` (revision 6729). The
supported desktop client is `sdlgpu`, using SDL 3.4 or later. It requests
`metal` on macOS and `vulkan` on Windows/Linux and checks the selected driver.
Device creation fails visibly if that backend is unavailable. There is no
OpenGL context or renderer fallback, and Windows does not fall back to D3D12.

The OpenGL backend, its platform context implementations, and the old SDL CD
driver have been removed. Shared map/model/material helpers retain their
upstream `engine/gl` filenames. Legacy `gl_*` console variables and material
blend tokens remain for configuration and shader-script compatibility.

## Differences from the previous renderer

This update improves Delta's existing SDL3 GPU backend. The table compares it
with that backend through commit `dd9044798`, before geometry caching,
clustered lighting, shadow bounds culling and pyramid bloom were introduced.
Both versions use SDL3 GPU with Metal on macOS and Vulkan on Windows/Linux.

| Area | Previous SDL3 GPU implementation | Current implementation |
| --- | --- | --- |
| World geometry | Repacked visible world vertices into CPU frame arrays and uploaded them every frame. | Keeps eligible immutable world vertices in GPU buffer pages after their first use. Visibility-dependent indices, animated models and changing vertex attributes still stream. |
| Realtime light assignment | Scanned lights and calculated mesh bounds for each draw, ranking at most 32 intersecting lights into draw uniforms. | Bins visible lights once per view on the CPU into a 16×9×24 frustum grid. Fragment shaders read the relevant light indices from SDL GPU storage buffers. |
| Dense lighting | A mesh could receive only its selected 32 lights, even if more intersected it. | Cells exceeding 128 entries evaluate the full visible light list. Fragments outside the grid also use the full list; neither case drops lights because of cluster capacity. |
| Shadow geometry | Submitted every collected caster to each active light's six cubemap faces. | Tests final caster bounds against the light sphere and each face before submission. Bounds include CPU skinning/deformations, and merged draws retain their combined bounds. |
| Shadow light selection | Allocated shadow slots as lights were encountered in per-mesh selection. | Ranks shadow candidates by estimated contribution per view and snapshots their position/radius for deferred submission. The shared frame budget remains eight 512×512 cubemap shadows. |
| Bloom | Applied a 7×7 filter, taking 49 scene samples per full-resolution output pixel. | Extracts bright values into up to five smaller levels, then filters and blends them upward before compositing. This changes the glow's spread. |
| Scene isolation | Lighting was prepared separately for each mesh as it was collected. | Shares immutable per-view light lists while preserving independent lists for repeated CSQC scenes, including the same camera rendered with different transient lights. |
| Diagnostics | Reported frame geometry, materials, lights, lightmaps and water views. | Also reports cached versus streamed vertices, geometry upload bytes, submitted/culled shadow draws, cluster indices and overflow cells. |

Geometry caching and shadow culling preserve the rendered result in the
documented comparisons. Bloom intentionally looks different. Scenes with more
than 32 contributing lights can also look different because the new lighting
path retains contributions the previous per-mesh selection omitted. Shadow
priority can change when more lights request shadows than the frame budget
allows. Existing material/blend order, lightmaps, CPU skeletal animation, FXAA,
HDR scene storage and SDR presentation continue through the same backend.

The earlier upstream FTE renderer is a separate comparison: this fork has
already replaced its OpenGL renderer and platform contexts with native SDL3
GPU pipelines and Metal/SPIR-V shaders. Legacy `gl_*` settings and shared
`engine/gl` helper paths support existing content and configuration. The
measurements here compare Delta's SDL3 GPU algorithms; upstream-wide visual
parity and performance against upstream renderers remain unestablished.

The [performance section](#renderer-performance) documents reference switches
and reproducible tests. The [validation record](#local-validation-record)
includes measured before/after results and the remaining platform limits.

## Menu usability

The engine Video menu offers display mode, resolution, interface scaling, and
shader-based display adjustments. The refresh-rate field appears when choosing
a size in exclusive fullscreen. Enter 0 for automatic refresh selection.
VSync offers Off and On. FXAA and floating-point scene storage are available
under Rendering Options.

**Apply Settings** tests the display and interface-size changes for 15 seconds.
Choose **Keep** to accept them or **Revert** to restore the previous values.
Escape and an unanswered countdown also restore them. Enter initially selects
Revert. The timer uses real elapsed time and continues while rendering is idle.
`vid_revert` restores a pending test from the console; without a pending test it
does nothing. A failed mode change restores the previous settings automatically.
Console `vid_restart` keeps its existing behavior and does not open this prompt.
Use **Save all settings** to persist accepted changes.

Hover over a setting or press **F1** on the selected row for its description,
console name, default, and any pending value. Help identifies settings requiring
video Apply/restart. F1 toggles keyboard help; **Delete** resets sliders,
checkboxes, and cvar dropdowns. Delete in a text field edits its text.

Texture Options labels the default **Crisp Pixels**. World/model textures use
`gl_texturemode nll`: nearest magnification, smooth mip transitions, and linear
minification to reduce distant shimmer. HUD/menu images use
`gl_texturemode2d GL_NEAREST`. Every built-in graphics tier selects these modes;
users can still change either filter afterward. Existing saved configurations
and custom presets retain their explicit settings. Font smoothing and Panini's
resampling filter are separate controls.

## Graphics controls

Use **Options → Texture Options**, **Lighting**, and **Rendering Options**,
or the console. These controls can be changed while playing. `seta` saves a
console setting; a plain variable assignment changes it for the current run.
The lighting menu retains upstream's Apply/video restart behavior.

| Effect | Console controls | Notes |
| --- | --- | --- |
| View projection | `r_projection 0/6` | Choose Regular or Panini under **Options → View Options → View Projection**. Panini reduces edge stretching at wide FOVs and keeps vertical lines straight. Applies immediately and saves in configs. |
| Field of view | `fov`, `cg_fov` | **Options → View Options → Field of View** offers 70–170. Both console names change the same saved setting, including in OpenArena. Wider console values work; regular perspective renders up to 179 degrees. OpenArena zoom and server FOV limits are preserved. |
| FOV convention | `scr_fov_mode 4` | The default menu label is **Classic 4:3 / Widescreen**; classic vertical coverage expands sideways on wider screens. |
| [Sector lighting](SectorLighting.md) | `r_sectorlighting 0/1/2/3` | Off, replace static lighting, modulate static lighting, or add classic distance and wall shading to sectors. |
| Map lighting | `r_fullbright 0/1` | Zero uses BSP lightmaps; one forces full brightness. |
| Normal maps | `r_normalmapping 0/1` | Normal textures are loaded independently of this switch so enabling it works immediately. |
| Specular highlights | `gl_specular 0/1`, `gl_specular_power` | Uses material gloss/specular maps and realtime lights; directional lightmaps also support static highlights. |
| Height/offset mapping | `r_glsl_offsetmapping 0/1`, `r_glsl_offsetmapping_scale` | Uses the alpha channel of normal maps for a single height offset. |
| Directional lightmaps | `r_deluxemapping 0/1` | Requires a map with directional lightmap data. |
| Realtime map lights | `r_shadow_realtime_world 0/1` | Uses `.rtlights` or optional imported map lights. |
| Realtime transient lights | `r_shadow_realtime_dlight 0/1` | Includes game and QuakeC dynamic lights. |
| Realtime shadows | `r_shadow_realtime_world_shadows 0/1`, `r_shadow_realtime_dlight_shadows 0/1` | Depth cubemap shadows. Choose **Realtime** or **RT+Shadows** separately for world and dynamic lights in Lighting Options. |
| Classic dynamic lightmaps | `r_dynamic 0/1` | Retains the generic engine lightmap path. |
| Static lightmap contribution with RT lights | `r_shadow_realtime_world_lightmaps` | Zero removes the static contribution; one retains it fully. |
| Water surfaces | `r_waterstyle 0/1/2/3` | Flat, classic, refraction, reflection + refraction. Per-fluid overrides include `r_slimestyle`, `r_lavastyle`, and `r_telestyle`. |
| Underwater view warp | `r_waterwarp 0/-1/1/2` | Disabled, FOV Warp, Shader, or Classic (Quake). Changes apply immediately when the camera is submerged. |
| Water transparency | `r_wateralpha` | Refractive surfaces retain their configured opacity too, including custom mod liquids. Alpha 1 keeps the texture opaque; lower alpha reveals refraction. Subject to server visibility rules and map overrides. |
| Slime/lava transparency | `r_slimealpha`, `r_lavaalpha` | Empty inherits `r_wateralpha`. These overrides use the same opacity rules as other liquids, including refractive styles; lower alpha allows refraction to show through. |
| Bloom | `r_bloom 0/1` | Nonzero values set its strength; `gl_bloom` is an alias. |
| Floating-point scene buffer | `r_hdr_framebuffer 0/1` | Selects RGBA16F when supported; SDR display output. |
| Exposure adaptation | `r_hdr_irisadaptation 0/1` | Retains the engine's exposure calculation. |
| Antialiasing | `r_fxaa 0/1` | Post-process FXAA. |
| Texture filtering | `gl_texturemode`, `gl_texturemode2d`, `gl_texture_anisotropic_filtering` | Separate world/UI filtering, mip limits and anisotropy. |
| Display adjustments | `gamma`, `contrast`, `brightness`, `v_contrastboost` | Applied in the GPU presentation shader. |
| Scene-only display adjustments | `vid_sceneonlygamma 0/1` | **Options → Video → Scene-Only Gamma**. Off adjusts the full image; on adjusts the 3D view before drawing HUD, menu, console, and other screen overlays. Takes effect immediately and is saved in configs. |

**Classic (Quake)** adapts the original software renderer's [screen warp](https://github.com/id-Software/Quake/blob/master/WinQuake/d_scan.c).
It shifts rows and columns in stepped sine waves and crops slightly at the
edges. It uses a 320×200 reference grid for the wave pattern and samples the
SDL3 GPU scene at its render resolution. **Shader** applies FTE's smoother
screen ripple, which fades toward the edges. **FOV Warp** gently pulses the
horizontal and vertical camera angles without a screen-space pass. Earlier
SDL3 GPU builds used that FOV effect for both Shader and FOV Warp.

Spasm, Vanilla, Normal, Nice, and Realtime select **Classic (Quake)**. Simple
and Fast (QuakeWorld deathmatch) select **Disabled**. Existing saved values
are read as-is, so choose Classic in Rendering Options or enter
`seta r_waterwarp 2` to update a saved configuration. Water Surfaces separately
controls the appearance of the liquid itself.

The old Gamma Mode selector has been replaced by Scene-Only Gamma. SDL3 GPU
always uses shader correction; legacy `vid_hardwaregamma` values do not select
a display method or bake gamma into newly loaded textures in this renderer.
When scene-only correction is enabled, bloom and FXAA also run before screen
overlays, keeping interface colors and text out of those effects. Offscreen
CSQC 2D textures retain their normal render order and are corrected with the
scene or overlay that displays them.

The renderer also handles fullbright textures, player-color overlays, animated
textures and model interpolation, CPU skeletal animation, classic layered skies
and skyboxes, fog, particles, decals, HUD/menus, screenshots, and CSQC 2D render
targets. Availability of an effect still depends on the supplied game assets.

For asset authoring and distribution, see [Textures and custom-map packaging](MapTextures.md).
The current native scene shader adds emissive RGB without multiplying by the
companion image's alpha. Use opaque black for non-emissive areas in `_luma`
or `_glow` images; the guide explains switch states and fallback fullbrights.

`gpu_info` reports the native driver, physical framebuffer size, frame geometry,
material counts, maximum lights per draw, shadow caster draws, loaded lightmaps,
fallback lightmap draws, and water views. Material counts are unlit, lightmapped,
model-lit, classic liquid, layered sky, enhanced liquid, and cube sky, in that order.
It also reports cached/streamed vertices, geometry upload bytes, submitted/culled
shadow draws, and per-view clustered light lists including overflow cells.
Texture allocation and streaming diagnostics are described below.
`-gpu_debug` enables SDL GPU debugging.

## Experimental texture streaming

World textures can use a budgeted mip streamer, disabled by default. To try it
with Arcane Dimensions selected:

```text
gpu_texturestream 1
gpu_texturebudget 128
vid_restart
map ad_tower
gpu_info
```

`gpu_texturestream 0` restores the prepared textures to full detail asynchronously.
Turning it back on reuses their mip cache. Enabling it in a session that started
with streaming disabled requires `vid_restart` to prepare the sources.
These are archived client settings; `cfg_save` saves the chosen values.
Map and mod authors can follow the [asset and packaging guide](MapTextures.md#texture-streaming).

The first version handles mipmapped 2D world images of at least 256 pixels on
their largest side, including embedded Quake BSP textures and external
replacements. UI, lightmaps, render targets, cubemaps, non-purgeable images and
small textures remain resident. Quake 1 brush textures now carry the world-image
flag, also making `gl_picmip_world` apply consistently to that loading path.

Loader jobs cache the decoded mip chain in one temporary file, capped at 1 GiB.
The cache is deleted when its last source is purged or the renderer shuts down.
Initial full-image decoding and mip generation still happen; this implementation
does not promise shorter loading times. It retains metadata rather than a full
CPU image for every streamed texture. Cache creation failure or exhaustion
leaves the affected texture on the ordinary resident path.

Visible meshes request detail using their UV density, distance and view size.
Requests from multiple surfaces/views take the finest required mip. Generated
coordinates and unusual uses conservatively request full detail. Unseen textures
retain a small mip tail; a grace period and delayed demotion reduce repeated
switching. Under budget pressure the streamer reduces requested detail further.
It reads mip tails on loader threads and replaces GPU allocations before frame
draws capture their texture/sampler handles. Read/upload failure retains the old
image and delays retries. Dynamic texture rewrites invalidate their cache source.

| Control | Default | Meaning |
| --- | --- | --- |
| `gpu_texturestream` | `0` | Prepare/enable world texture streaming; restart after first enabling. |
| `gpu_texturebudget` | `128` | MiB budget for image allocations, including pinned images. |
| `gpu_textureupload` | `8` | MiB upload allowance per frame. One oversized texture may progress alone. |

At most two reads or completed uploads are outstanding. Queued mip data normally
stays within twice the upload allowance, with a 16 MiB minimum; a single larger
texture may exceed that staging limit. GPU replacement briefly needs both old
and new allocations, and SDL can retain retired resources until submitted work
finishes. The budget is soft: pinned images and the minimum mip tails can exceed
it. An excessively small budget visibly blurs textures.

`gpu_info` reports estimated image payload bytes, the managed resident/full
comparison, reduced textures, pending jobs, ready data, uploads, failures and
temporary-cache size. `r_imagelist` also uses the SDL GPU image allocation's
physical dimensions/format for its memory estimate. These are texture payload
estimates, not a driver VRAM measurement; backend padding, scene/shadow targets,
geometry, staging and retired allocations are outside that estimate.

### Developer integration

The policy, temporary mip source and read queue live in
[`engine/sdlgpu/gpu_stream.c`](../engine/sdlgpu/gpu_stream.c). Texture creation,
uploads, payload accounting and sampler filtering remain in
[`gpu_image.c`](../engine/sdlgpu/gpu_image.c). The hooks are:

- `Renderer_Init` registers the cvars before startup configs execute.
  `GPU_StreamInit` captures whether sources should be prepared for this renderer
  session, and creates the cache mutex before image loading begins.
- The raw and file-backed image loading paths call `GPU_StreamPrepare` after
  mip generation/format conversion, before queuing the main-thread upload. New
  world-image loading paths should preserve `IF_WORLDTEX` and follow this order.
  Unsupported encodings, incomplete mip data and excluded image flags fall back
  to ordinary resident loading.
- `GPU_LoadTextureMips` registers the prepared source and initially uploads a
  small mip tail. `image_t` retains its logical dimensions; `gpu_image_t` records
  the physical allocation and first retained mip. Keep these distinct so
  streaming does not alter UV tiling, image-size queries or sampler mip caps.
- `GPU_StreamMesh` in `gpu_backend.c` submits visible-surface requests, taking
  the finest request for shared images across views. Immutable geometry caches
  its UV-density estimate. Uses without a suitable estimate request full detail.
- `GPU_StreamFrame` runs at the start of `GPU_BeginFrame`, before draws capture
  native texture/sampler handles. Loader jobs only read cached CPU mip data;
  their main-thread completion callback queues ready data. GPU replacement
  happens at that frame boundary and retains the old allocation on failure.

Use `GPU_DestroyTexture` for final image destruction: it drains an outstanding
read for that source, frees ready data and releases its cache reference as well
as the GPU image. A dynamic rewrite of a registered image invalidates its source
and returns it to ordinary resident uploads. Renderer shutdown synchronizes
workers before destroying images/device state. Do not upload a completed stream
job directly inside an arbitrary main-thread callback: the frame may already
contain draw records referencing the old native handles.

The initial policy plans approximately every 0.2 seconds, retains recently used
detail for two seconds and delays demotion until at least one second after a
replacement. Its fallback tail starts at a largest dimension of 64 pixels where
available. It does not predict movement or prefetch around teleports. Keep the
policy and cache bounds explicit when extending it; budgets cannot reclaim
non-streamed allocations or native resources still in flight.

### Validation

The isolated tower fixture uses owned data, an author-supplied tower overview,
a second viewpoint and a rotating camera. It checks residency reduction, forced
budget pressure, asynchronous restoration, pixel equivalence in the paused view,
lightmaps, video restart and cache cleanup on a map change:

```sh
python3 tools/gpu_texturestream.py prepare /path/to/Quake --out build/texturestream-tower
python3 tools/gpu_texturestream.py run build/fteqw --out build/texturestream-tower
```

Use a separate output directory and `run ... --debug` for GPU validation. Add
`--warmup 20` when preparing a debug/sanitized fixture so loading completes before
the pause/captures. Sanitized timing is not a performance result.
The fixture writes screenshots, `stream.log` and `results.json`. On the initial
Metal tower comparison, 73 managed textures dropped from 97.333 MiB to 33.021 MiB
with an identical paused scene crop. At 2940x1846, a Release fullscreen run measured
405.52/403.24/399.49 FPS for resident/streaming/resident, with p95 frame times of
2.908/2.931/3.109 ms. That comparison establishes a memory saving with similar
throughput, not a demonstrated FPS improvement. The 64 MiB sweep stayed near
63.1 MiB of image payload and performed new mip uploads as the camera turned.
This is scene-specific validation, not a complete playthrough or validation on
Vulkan. The graphics runner disables audio. Full UBSan testing currently stops
on existing signed shifts in `snd_mem.c:GetLittleLong` and
`sv_send.c:SV_CalcClientStats`, before the streaming comparison can complete.
An AddressSanitizer build with SDL GPU debugging completed the tower fixture,
including movement, restoration, restart and map change, without memory or GPU
validation errors. Its enabled/restored paused scene crops also matched exactly.

## Current implementation limits

This is a working desktop renderer migration, **not full upstream visual parity**.
The following work remains before that claim is appropriate:

- Custom GLSL/HLSL shader programs need native SDL GPU ports. Supported builtin
  programs use the new scene shader; unsupported programs use available material
  passes. A successful material fallback does not reproduce arbitrary shader code.
- Material permutations are incomplete: PBR, reflection cubemaps, projected and
  spot lights, light cubemap filters, soft particles, skeletal-specific effects,
  tessellation, and some specialized texture-coordinate/deformation generators
  need implementation and asset coverage. Height mapping is a simple offset,
  rather than the upstream relief-mapping path.
- Q3/CSQC portal cameras, skyrooms, recursive mirrors, VR/stereo, and nonstandard
  projections other than Panini have not been ported. Water subviews exclude other reflective or
  refractive surfaces to prevent recursion. Particle-driven ripple maps are not
  implemented; water styles 4/5 currently use style 3.
- Clustered forward lighting bins visible lights once per view into a 16×9×24
  frustum grid with logarithmic depth slices. Assignment currently runs on the
  CPU; SDL GPU storage buffers provide per-cluster light indices to the shader.
  Cells exceeding 128 lights evaluate the complete visible light list instead
  of dropping lights. Eight lights can have 512×512 cubemap shadows per frame.
  The engine's separate transient-light budget still applies.
  Experimental `gpu_shadowcache 1` lets realtime world lights reuse cubemap
  faces that contain only unchanged opaque world geometry. A face with a
  moving caster, a cutout, or other geometry that cannot be cached is drawn
  normally. Reuse requires world-vertex caching and shadow culling. It uses
  the existing cubemap storage and reports reused faces in `gpu_info`.
- Up to four water planes receive separate views per frame. Subview visibility
  is conservative because legacy opaque-water VIS can omit required geometry;
  frustum, backface, clip-plane and depth culling still apply. The default view
  size is half resolution, controlled by `r_refractreflect_scale`.
- The window presents SDR. HDR framebuffer storage is separate from HDR display
  output, which is not implemented. FXAA is available for antialiasing.
- Windows/Linux Vulkan builds and runtime behavior require testing on those
  systems. The manual desktop CI matrix is prepared locally but has not run.
  Controllers, microphone capture, IME, multi-monitor fullscreen, and the full
  collection of supported games/mods need additional hardware/content coverage.

Only the desktop CMake build is supported by this fork. Old mobile/console
and distribution files are retained as upstream history, not supported recipes.
The obsolete automated Forgejo publication workflow has been removed; GitHub's
replacement workflow is manual and has no upload/publish step. Upstream binary
self-updates are disabled so they cannot replace the fork with an upstream build.

## Desktop validation

On macOS/Metal, the client, dedicated server, compiler, QuakeC VM, QTV, and
configured plugins built successfully. The compiler/VM regressions and
sanitizer networking tests passed, along with native HTTP file transfers and
a WebSocket game connection delivering reliable chat. The Quake 1 graphics
integration checks passed, including lighting, graphics switches, offscreen
rendering, video restart, and Ogg decoding. OpenArena checks passed for camera
turning, movement, weapon visibility, and video restart. Native Windows/Linux
runtime coverage remains pending.

## Reproduce the menu checks

On macOS/Linux, the native menu regression requires a C compiler, `pkg-config`,
SDL3 development files, and Pillow. Build `fteqw`, then run:

```sh
python3 tools/gpu_menu.py /path/to/Quake --out build/menu-qol
```

Choose a new output folder each time. The test reads supplied PAK files and
builds a temporary input plugin in that folder. It checks the 15-second timeout
while minimized, Keep, Escape, default Revert, console rollback, window-size
restoration, filtering in all seven built-in tiers, manual filtering overrides,
F1 help visibility and Delete reset. Logs, screenshots, and `results.json` stay
in the output folder. Inspect the confirmation and pending-value captures too.
This validation passed on macOS/Metal; Windows/Linux runtime checks are pending.

## Reproduce the integration test

The test requires legally supplied Quake data, Pillow, PNG support, and `fteqcc`.
It creates an isolated directory with links to the supplied pak files, synthetic
normal/gloss textures, one `.rtlights` fixture, a small client QuakeC program,
and an offscreen-target material. It does not modify the original game data.

```sh
cmake --build build --target fteqw fteqcc --config Release --parallel
python3 tools/gpu_integration.py prepare /path/to/Quake --qcc build/fteqcc
python3 tools/gpu_integration.py run build/fteqw
```

For multi-configuration builds, use `build/Release/fteqw.exe` and the corresponding
compiler executable. `--out` and `--log` select isolated output paths. `check`
can revalidate an existing completed run. Do not run two tests against the same
output directory concurrently. The engine run takes about 85 seconds.

The script pauses the simulation and compares screenshot pairs after changing
one control. It checks distinct images for normal/specular/offset mapping,
world/dynamic lighting, shadows, bloom, HDR, FXAA, and water reflection/refraction.
It then changes maps, checks a red/blue CSQC offscreen texture, restarts video,
and checks it again. It verifies static map lighting against `r_fullbright 1`,
restores lighting after the toggle and another restart, and opens Video Options
to check resolution selection. If `id1/music/track02.ogg` is supplied, it links
that file into the test directory and verifies successful stereo PCM decoding.
It rejects engine/GPU errors and writes `results.json`.
Image differences verify that controls affect output; they are not a proof of
pixel equivalence with upstream or broad mod compatibility.

The E1M1 slime regression uses `--profile slime` with each of the `prepare`,
`run`, and `check` commands. It switches through normal, nice, and realtime
presets at a fixed pool camera; checks surface colour and blackened room
geometry; then exercises explicit transparency, reflection, underwater views,
animated surface textures, and video restart. Results are in `slime-results.json`.

The Arcane Dimensions hub regression uses `--profile ad` with the same
commands. Supply a game folder containing both `id1` and `ad_v1_80p1final`;
only its PAK files are linked/copied into the isolated output. Fixed cameras
check the blood surface under normal/nice/realtime, reflective liquids, the
custom cube sky versus fast sky, a user sky override and restoration, surface
animation, preset restoration, and video restart. Results are in
`ad-results.json`. Screenshots are in the isolated mod directory.

The `--profile tears` regression loads Arcane Dimensions `ad_tears` using the
same isolated PAK links. Entrance lettering/vines and a foliage alcove are
captured across normal/nice/realtime and video restart. A fixture light in the
alcove makes the plants and their shadows visible. `gpu_info` reports cutout
draws, missing base-texture bindings, and cutout shadow caster batches; the
checker requires valid bindings and complete lightmaps across the run. Results
are in `tears-results.json`. Inspect the captures for transparent gaps; the
binding checks alone cannot verify the silhouette of every texture.

## Renderer performance

Adjacent draws with identical pipeline state, viewport/scissor, textures and
uniforms are combined without sorting or changing triangle/blend order. Index
rebasing respects 16-bit buffer limits. For non-RT material passes, state is
prepared once and subsequent meshes append directly to the draw; RT lighting
uses a shared per-view list by default, with per-mesh selection retained in the
reference mode. Each render pass reuses unchanged uniforms,
samplers and pipeline bindings, and frames without shadow lights skip repeated
clears after the fallback shadow resource has been initialized.

Immutable world vertices remain in GPU buffer pages after their first use.
The frame streams visibility-dependent world indices, UI geometry and most model
geometry. Eligible KVX poses keep both vertices and indices resident. Materials
with deformations, generated or animated UVs, entity colour,
or vertex lighting use the streaming path. Pages preserve adjacent batching and
16-bit index limits; map/mesh rebuilds and video shutdown invalidate the cache.
Shadow caster bounds cover final deformed/skinned positions and are tested
conservatively against each light sphere and cubemap face before submission.

World mesh lookups use a growing hash table with open addressing. BSP batches
retain their complete shadow mesh lists and bounds when the map loads, avoiding
a full surface scan for every shadow batch. Eligible opaque faces outside all
active shadow cubemaps are rejected before draw construction. Shadow-face reuse
keeps its complete caster set for invalidation. Clustered lighting also shares
prepared material state across meshes. Water subviews reject eligible cached
faces against their clipping plane before constructing additional draws.

On 2026-12-10, Release measurements on Apple M2 with Metal at 2940×1846 used
a fixed camera at the AD Tears entrance and the existing CSQC graphics fixture.
The fixture supplies a transient light. Map light import was disabled for the
preset comparison and enabled separately for the imported-light stress case.

| Fixed-camera configuration | Before | After |
| --- | ---: | ---: |
| Realtime preset | 3.27 FPS | 26.14 FPS |
| Realtime with imported map lights | 3.08 FPS | 17.57 FPS |
| Realtime with classic water | 4.50 FPS | 147.15 FPS |

For M2 play, select Realtime, then enter `r_waterstyle 1` to use classic Quake
water. Refraction remains expensive in this scene because it creates multiple
additional world views. A separate live camera sweep with classic water and
realtime shadows enabled averaged 154.26 FPS, with 10.862 ms p95 and 11.542 ms
p99 frame intervals. These scene-specific measurements cover the entrance and
camera sweep. Performance elsewhere depends on map geometry, lights and effects.

Shadow-culling on/off/on captures matched pixel for pixel. The renderer math
test and native Metal graphics and AD Tears suites passed, including lighting,
cutout shadows, liquids, offscreen rendering, map changes and video restart.
Native Vulkan runtime validation remains pending.

Bloom uses up to five downsampled levels and filtered upsampling rather than
49 scene samples at every full-resolution output pixel. This intentionally
changes the glow's spread. HDR scene storage and scene-only gamma retain their
existing ordering; screen overlays remain outside scene-only bloom.

These non-archived diagnostic settings apply immediately and default to one:

| Control | Reference mode | Default mode |
| --- | --- | --- |
| `gpu_staticgeometry` | 0: stream world vertices | 1: cache immutable world vertices |
| `gpu_kvx_cache` | 0: stream KVX meshes | 1: share resident KVX mesh buffers across instances |
| `gpu_shadowcull` | 0: submit all shadow casters | 1: light/face bounds culling |
| `gpu_shadowcache` | 0: redraw every shadow face (default) | 1: reuse eligible realtime world shadow faces |
| `gpu_bloom_pyramid` | 0: original full-resolution bloom | 1: downsample/upsample pyramid |
| `gpu_clustered` | 0: original ranked 32-light-per-mesh selection | 1: clustered forward lighting |

`gpu_clustered 2` evaluates the complete per-view light list through the same
storage buffers, providing a reference for scenes with more than 32 lights and
overflow cells. It can be expensive. Clustered lists are independent for main,
Panini, reflection/refraction and offscreen views. Light styles and dynamic
lights are refreshed each frame. Opaque and blended material order is retained.

`gpu_benchmark 10 label` measures frame throughput, median/p95/p99 and worst
frame intervals, CPU acquisition, scene construction and command encoding time.
It also reports first-frame encoding time separately from the later-frame mean.
Percentiles use the latest 16,384 intervals at most; the mean and maximum cover
the whole run. Append `world` to wait for the first submitted frame that draws
the active map, which is useful when arming the benchmark before `map`.
For steady-state measurements, warm up first. Use a Release executable
without `-gpu_debug`, `vid_vsync 0`, a high `cl_maxfps`,
and `cl_idlefps 0` for throughput measurements. Swapchain acquisition includes
GPU/presentation backpressure; these are CPU stage timings, not GPU timestamps.
`gpu_batching 0/1` provides reference/optimized submission for image comparisons.
It defaults to one, resets on video restart, and does not change graphics cvars.

The controlled performance test uses the same owned game data as the AD tests:

```sh
python3 tools/gpu_performance.py prepare /path/to/Quake --qcc build/all/fteqcc
python3 tools/gpu_performance.py run --client build/fteqw --target-fps 60
```

The fixture records cold and warm entrance passes before the paused batching
comparison and live camera sweep. Start a fresh process for each run. “Cold”
means the first rendered world frame in that process; map loading before that
frame and driver caches from previous processes are outside the measurement.
Use the same scene, drawable resolution (printed in the log), display mode and
release build options for Metal and Vulkan comparisons. The checker records
the backend and timing samples in `performance-results.json`. Use a native
Windows or Linux run for Vulkan and a native macOS run for Metal. The
Windows build will need the paths to `fteqcc.exe` and `fteqw.exe`. The
[dedicated-server benchmark](Networking.md#dedicated-server-performance) can run
separately on the same machines.

The config selects fullscreen, pauses the entrance scene for reference/batched
captures and benchmarks, then unpauses and rotates the camera through a full
sweep. The checker compares map pixels and geometry counts, checks lightmaps,
and optionally enforces average and p95 frame time against a target. Results
are in `performance-results.json`. Performance varies with scene, resolution,
build type and machine load; avoid compiling or running other engines during
measurements. This is a renderer test at the entrance, not a traversal of the
entire map or a direct benchmark against another engine.

A Metal System Trace on Apple M2 at 2940×1846 measured 5.04 ms median GPU
active time for the paused batched entrance and 2.28 ms during the live sweep.
The scene pass accounted for 3.73 and 1.57 ms respectively. The trace sums the
union of active GPU intervals per frame and uses interior windows from each
phase. Instruments listed generic encoder names, so pass roles were matched
to submission order in the renderer. Work from different GPU channels can
overlap.

The SDL GPU backend now uploads just the dirty rectangle of a resident
packed 32-bit lightmap when possible. Consecutive dirty rectangles share
a transfer buffer and a copy submission. New textures, forced refreshes,
other formats, and invalid or full-atlas rectangles use the full upload path.
`gpu_lightmap_partial 0` selects the full path for comparison. The benchmark
reports average lightmap upload bytes per sampled frame, separately from
geometry uploads.

```sh
python3 tools/gpu_performance.py prepare /path/to/Quake --qcc build/all/fteqcc --lightmaps --out build/lightmap-validation
python3 tools/gpu_performance.py run --client build/fteqw --lightmaps --out build/lightmap-validation --log build/lightmap-validation/renderer.log
```

This fixture keeps the camera and render settings fixed and switches from full
uploads to partial uploads and back. It compares the captures and verifies
that uploads ran in all three phases, every atlas was available, and partial
uploads transferred fewer bytes. The report is `lightmap-results.json`.

The renderer comparison suite checks caching against streamed geometry in the
same paused AD Tears scene, including a stream/cache/stream benchmark sequence,
map changes and video restart. Its effects profile checks legacy/full/clustered
lighting, 64 transient lights, 160 map lights with overflowing cells, shadow
culling and cache reuse, Panini and HDR water subviews, repeated CSQC cameras with different
lights, bloom and scene-only UI preservation:

```sh
python3 tools/gpu_renderer.py prepare /path/to/Quake --profile geometry --out build/renderer-geometry
python3 tools/gpu_renderer.py run build/fteqw --out build/renderer-geometry
python3 tools/gpu_renderer.py prepare /path/to/Quake --profile effects --out build/renderer-effects
python3 tools/gpu_renderer.py run build/fteqw --out build/renderer-effects --debug
ctest --test-dir build -R gpu-renderer-math --output-on-failure
```

Use fresh output directories. `--qcc` selects a different compiler executable.
For fullscreen effects throughput, add `--fullscreen` to the effects `prepare`
command and omit `--debug` from `run`.
Each run writes `renderer.log`, screenshots and `results.json`. Run performance
measurements without `--debug` and without another engine or build running.
The data-free math test checks shadow clip planes/sphere boundaries and
conservative cluster coverage under off-centre/flipped projections.

### KVX pose cache

The KVX cache keeps each eligible pose surface's vertices and indices in shared
GPU buffers. Entity transforms and lighting still apply per instance. Buffer
ownership follows the model and the cache is rebuilt after a video restart.
The cache is limited to 64 MiB. A surface uses streamed geometry when its
material needs per-entity vertex attributes or its buffers cannot be cached.

The [KVX preview stress test](Tools.md#animated-grid-room) draws 84 props from
eight KVX poses. On macOS arm64 with Metal, at 2940×1846 fullscreen with GPU
validation enabled and VSync disabled, two animated runs per mode measured
59–61 FPS with streaming and 324–350 FPS with the cache. After warmup, total
geometry uploads dropped from 92–95 MB per frame to 726 bytes, with 9.6 MB of
resident KVX data. The cached and streamed captures matched pixel for pixel
in the preview room, with realtime shadows, and with GPU occlusion enabled.

With `r_kvx_lod_distance 512`, distant KVX entities can use a lower embedded
mip. In the Proving Grounds entrance hall (`vd_gallery`), separate Metal runs
at 2940×1846 with VSync off and the pose cache on measured 85.9 FPS at full
detail and 347.8 FPS with the cutoff. Each run measured six seconds from a
paused entrance view after warmup. Submitted vertices fell from 1.31 million
to 419,000 per frame, and geometry uploads fell from 52.0 MB to 6.9 MB per
frame. The full-detail scene nearly filled the 64 MiB KVX cache, so the
result includes the benefit of streaming less geometry. Gains depend on
view, model density, and cache pressure.

The same entrance view also benefits from choosing among the embedded mips
by their estimated screen footprint. With the 512-unit cutoff held constant,
two fresh six-second Metal runs per mode at 2940×1846 measured 319–353 FPS
with the first reduced mip and 415–418 FPS with `r_kvx_lod_pixels 6`.
Submitted vertices fell from 417,000–422,000 to about 120,000 per frame.
Zooming from a 90° to a 45° field of view increased the adaptive vertex count
as the renderer selected finer mips.

### Brush models buried in solid space

On Quake 1 maps, the SDL GPU renderer skips an inline brush model when
its bounding box at the rendered position touches no non-solid BSP leaves.
This prevents a fully retracted lift from fighting with the floor for depth
when their surfaces are flush. As soon as the bounds reach a non-solid leaf,
the model passes this check again. Collision and game logic are unchanged.

The check runs automatically, independently of entity PVS checks,
`gpu_occlusion` and the polygon-offset map list. It skips rotated or scaled
models, weapon models, entities with depth overrides and views without a
world. If the box touches too many leaves to enumerate, the renderer keeps
the model eligible for drawing.

### Experimental GPU occlusion culling

Use `gpu_occlusion 1` to enable occlusion culling for eligible batches in the
main SDL GPU scene. Use `gpu_occlusion 0` to restore the default path. The
setting applies immediately and is not saved in the config. BSP/PVS and frustum
culling still run first.

The renderer snapshots depth from earlier in the same frame and reduces it
to the farthest depth in each 8×8 tile. A batch can be skipped only when its
whole projected bounds lie behind every tile they cover. Draws with
near-plane intersections or incompatible depth state use the regular path.
`gpu_info` reports how many batches were tested, independent of how many the
GPU skipped.

Local Metal validation on 2026-11-24 used a MacBook Air with an Apple M2
(10-core GPU, 8 GB unified memory), macOS 27.2.1 and SDL 3.4.20. An isolated
Metal test rejected a fully hidden draw and preserved a visible draw and a
draw overlapping a partial tile. An in-game AD Tears comparison with Metal
validation tested 82 batches and produced pixel-identical screenshots with
culling on and off at 1600×1200. The renderer math test also passed.
The Vulkan shaders passed SPIR-V validation. Native Vulkan runtime testing
remains deferred.

The 1600×1200 timing run used paused scenes and measured Metal command-buffer
duration directly. Each scene ran for four seconds with culling off, on, then
off again. The off column averages the two off-run medians. Windowed throughput
was about 60 FPS throughout.

| Scene | Batches tested | Median off | Median on | GPU time change |
| --- | ---: | ---: | ---: | ---: |
| AD Tears of the False God | 81 | 9.74 ms | 9.90 ms | +1.7% |
| Quake E1M1 | 3 | 13.99 ms | 14.67 ms | +4.9% |
| Quake E1M2 | 7 | 14.22 ms | 13.99 ms | −1.6% |

The render-pass split can add color and depth store/reload traffic on Metal.
Depth reduction and batch testing also have a cost. PVS and frustum culling
can leave few candidates, and batches that span visible and hidden surfaces
remain eligible for rendering in full. The timing run did not count rejected
batches. The small E1M2 improvement needs replication, and the measured
regressions support keeping the feature opt-in.

## Local validation record

On 2026-11-21, CPU sampling in AD Tears showed that full lightmap uploads
were the largest sampled cost in scene construction. At 2940×1846 on
macOS arm64/Metal, the full/partial/full comparison measured:

| Upload mode | Lightmap bytes/frame | Average CPU scene build | p99 frame interval | FPS |
| --- | ---: | ---: | ---: | ---: |
| Full | 16,777,216 | 6.258 ms | 8.281 ms | 142.30 |
| Partial | 7,518,488 | 4.923 ms | 6.689 ms | 173.44 |
| Full again | 16,777,216 | 6.290 ms | 8.800 ms | 140.76 |

The three captures matched pixel for pixel and retained all 760 lightmaps.
The upload savings depend on the size of the changed regions. Vulkan runtime
validation is pending.

On 2026-11-21, the Release AD Tears benchmark passed on macOS arm64/Metal
at 2940×1846. The paused comparison matched the checked map pixels exactly,
retained geometry and lightmaps, and reduced draws from 11,342 to 183.

| Pass | FPS | p99 frame interval | Worst interval | First frame encoding |
| --- | ---: | ---: | ---: | ---: |
| Cold entrance | 134.49 | 10.341 ms | 34.506 ms | 2.944 ms |
| Warm entrance | 138.62 | 9.590 ms | 10.416 ms | 0.232 ms |
| Paused reference | 83.08 | 13.852 ms | 19.833 ms | 4.183 ms |
| Paused batched | 142.62 | 8.465 ms | 11.558 ms | 0.249 ms |
| Live camera sweep | 266.83 | 8.184 ms | 10.475 ms | 0.163 ms |

These are results from one machine and one run. The equivalent native Vulkan
run is pending.

On 2026-11-20, a paused Quake `start` fixture with eight realtime world lights
ran at 155.28 / 164.65 / 155.10 FPS with shadow caching off / on / off on
macOS Metal at 2940×1846. The cache reused 25 of 48 cubemap faces and reduced
shadow submissions from 905 to 741 per frame. Cached and uncached captures
were pixel-identical in the Metal effects suite. This is a scene-specific
result. Vulkan runtime validation is pending.

On 2026-10-26, on macOS arm64/Metal with the Release client:

- In one paused AD Tears run at 2940×1846, streamed/cached/streamed geometry
  measured 131.68/145.71/132.81 FPS. The map comparison was pixel-identical and
  all three phases submitted 59,028 vertices and 184 draws. Geometry uploads
  fell from 4,932,342 to 1,519,462 bytes per frame after cache warmup.
- The fullscreen effects fixture at 2940×1846 measured 170.01 FPS with the
  original bloom filter and 256.67 FPS with the pyramid, without GPU debugging.
  Both phases submitted 45,193 vertices and 283 draws. The filter's appearance
  changes intentionally; these are scene-specific throughput measurements.
- The native GPU-debug effects comparison was pixel-identical for reference
  versus clustered lighting, shadow culling, 64 transient lights, 160 map lights
  including overflowing cells, Panini, same-camera CSQC scenes with different
  light sets, and HDR reflection/refraction subviews. Scene-only bloom preserved
  UI pixels. Shadow culling reduced one fixture's submissions from 432 to 56.
- The standard graphics integration and Panini suite passed, including static
  lighting, lightmaps, offscreen rendering, map changes, split/RTT views and
  video restart. OpenArena gameplay checks passed for camera turning, movement,
  weapon visibility and restart after first-launch certificate generation had
  completed. SPIR-V regeneration/validation passed. Conservative light and
  shadow math tests passed normally and with AddressSanitizer/UBSan.
- Native Windows/Linux Vulkan runtime validation remains pending. The light
  binning runs on the CPU.

On 2026-10-09, on macOS arm64 with AppleClang and SDL 3.4.18:

- Debug desktop client and image utility built successfully.
- The default Release build, including dedicated server, tools, and available
  optional plugins, built successfully. Optional dependencies are reported by CMake.
- Native Metal shaders compiled at runtime with `-gpu_debug`; the integration
  run completed without reported GPU or engine errors.
- Quake `start` and `e1m1` rendered using isolated game data. All screenshot
  switch checks and CSQC offscreen/map-change/video-restart checks passed.
- Restored BSP lightmap allocation by declaring the wall program's lightmap
  samplers, and restored the overbright scale removed during CPU packing.
  All lightmaps loaded with zero visible wall draws using a white fallback.
  Static lighting recovered after toggling `r_fullbright` and restarting video.
- The client now links the detected libvorbisfile and its headers. The supplied
  `track02.ogg` decoded to 16-bit stereo PCM without library-loading errors.
- Resolution menus clamp oversized modes to the last available size and use
  virtual dimensions for 2D choices. Opening Video Options at a Retina
  1600x1200 framebuffer produced no `Fixed initialvalue for Size` warning.
- Embedded SPIR-V shaders passed `spirv-val` after compilation with glslang.
  Native Vulkan execution has not been verified on this Mac.
- The client linked SDL3 and contained no OpenGL framework dependency.
- The native in-game texture, lighting, and rendering menus were captured and
  inspected with the new controls visible. Both portable QuakeC packages passed
  ZIP integrity checks.

Generated screenshots, logs, and test results remain under ignored `build/`.
No game data or test artifacts are included in the source, and nothing has been
pushed or published.

On 2026-10-10, the E1M1 slime regression passed on the same Mac. Refractive
slime/lava now retain their surface according to the fluid alpha setting,
and advanced liquids animate their surface texture as well as the refracted
view. Refraction uses tint and grazing-angle blending instead of a fixed 85%
replacement of the liquid surface. Tangent-space directional lightmaps are
transformed into world space before lighting, fixing black
patches when the nice preset generates `.lux` data. Normal/nice/realtime
visibility, explicit transparency, reflection, underwater views, surface
animation, and video restart were checked. Debug and Release builds succeeded;
the embedded Vulkan shaders were regenerated and validated with `spirv-val`.
The broader graphics suite also passed again, including ordinary water,
lighting/shadows, normal/specular/offset mapping, post-processing, offscreen
targets, and the earlier lightmap/Vorbis/resolution-menu regressions.

The Arcane Dimensions `start` regression also passed on 2026-10-10. Programs
attached to individual material passes now select their native scene mode.
`defaultskybox` uses a dedicated cube sampler in both Metal and SPIR-V, with
properly typed fallback bindings and the existing geometry/depth mask. The
hub's `moonrise_` sky rendered across normal/nice/realtime; fast sky, sky
replacement/restoration, and video restart worked. The resolved liquid alpha
is carried from the material generator to refraction for all liquid names,
including `*waterblood`, map overrides, and per-fluid alpha settings. Blood
remained red across the presets, while reflections and surface animation
remained visible. The E1M1 slime suite passed again, including transparency
and underwater views. Debug and default Release builds succeeded.
The full graphics suite passed again after these changes, including an explicit
opaque/transparent ordinary-water comparison, lighting/shadows, normal/specular/
offset mapping, post-processing, offscreen targets, static lighting recovery,
Vorbis music decoding, and the resolution menu. Embedded Vulkan shaders passed
`spirv-val`; execution was verified using native Metal on this Mac.

The `ad_tears` cutout regression passed on 2026-10-10. Wall and skin programs
now declare their named diffuse sampler instead of reserving an empty explicit
texture stage. This restores embedded fenced textures such as `{vinehang1`,
`{vine3`, `{plant_03`, and the map's title lettering. Program `MASK`/`MASKLT`
cutoffs are applied by the scene and shadow shaders in both Metal and SPIR-V;
shadow batch merging retains distinct cutoff values. Entrance lettering/vines
and plant silhouettes were visually inspected. All cutout draws used real
base textures across normal/nice/realtime and restart, with complete lightmaps
and no reported engine/GPU errors. The lit foliage fixture also exercised
cutout shadow caster batches. Debug and default Release builds succeeded;
SPIR-V validation and the full graphics suite passed again.

On 2026-10-10, the optimized primary Release executable passed the performance
test on native Metal at 2940x1846. Faithful reference submission averaged
84.07 FPS with 11,353 draws; batching averaged 136.19 FPS with 186 draws and
the same 59,184 vertices. Command encoding fell from 3.971 to 0.313 ms. Batched
p95 frame time was 8.118 ms; the unpaused camera sweep had a 7.167 ms p95.
Reference/batched map pixels in the checked region matched exactly, with all
760 lightmaps loaded. Both phases met the 60 FPS target. These reference numbers
compare submission modes in the final renderer; they are not the original
renderer's frame rate in another camera/build configuration.

The primary `build/fteqw` is now Release rather than Debug. CMake also defaults
new single-configuration builds to Release when no build type is selected;
explicit Debug builds remain available. SDL worker threads requested with small
stacks now receive at least 1 MB: the optimized model loader's stack exceeded
the old 256 KB hint when SDL3 began honoring it. This fixes the Release startup
crash observed while validating `ad_tears` with loader workers enabled.
The full graphics suite passed on the rebuilt primary Release client with GPU
debug validation, including lighting/shadows, normal/specular/offset maps,
post-processing, liquids, offscreen targets, static lighting recovery, music
decoding and resolution menus. The `ad_tears` cutout regression also passed
across normal/nice/realtime and video restart with no missing base textures or
lightmap fallbacks. The optimized Debug client was compiled separately and is
retained locally as `build/fteqw-debug-optimized`; performance figures above
refer to Release.

### Explosion sprite regression

`defaultsprite#MASK` rejects transparent texture pixels before vertex alpha is
applied. Its mask differs from the inverse opaque pass used by wall/skin programs.
The SDL GPU sprite mask now follows that rule without forcing the surviving
pixels opaque, preserving fades. Metal and Vulkan use the same comparison.

The fixture renders Quake's actual explosion sprite frames 0, 3, and 5 over a
uniform backdrop. It checks transparent corners, quarter-alpha fades, premultiplied
and additive sprite modes, and restoration after `vid_restart`:

```sh
python3 tools/gpu_sprites.py prepare /path/to/Quake --qcc build/all/fteqcc
./build/fteqw -nohome -basedir build/spritedata -quake -window -width 800 -height 600 -gpu_debug +exec gpu-test.cfg > build/sprite-after.log 2>&1
python3 tools/gpu_sprites.py check
```

macOS Metal validation reproduced the inverted explosion mask before the fix
and passed all fixture cases after the fix. The existing Arcane Dimensions
foliage test also passed. Vulkan shader binaries passed SPIR-V validation;
Vulkan runtime testing remains pending.

## Model replacement textures

With `gl_load24bit 1`, Quake model skins can be replaced in the active game
folder's `textures/models` directory. For example, `qw/textures/models/g_rock2_0.tga`
replaces skin 0 of `progs/g_rock2.mdl`, and
`qw/textures/models/quaddama_0.png` replaces skin 0 of `progs/quaddama.mdl`.
PNG and TGA are supported; use `_1`, `_2`, etc. for other skin indices.
Existing explicit FTE paths such as `qw/progs/g_rock2.mdl_0.tga` retain priority.
Multiplayer rulesets can restrict replacements of sensitive models.
Restart the renderer with `vid_restart` after adding or changing files.

The model texture regression renders actual Quake models with distinct PNG/TGA
skins, checks explicit-path priority, tests `gl_load24bit 0` and missing-image
fallbacks, and compares captures before and after a video restart:

```sh
python3 tools/gpu_model_textures.py prepare /path/to/Quake
for case in compat direct disabled missing; do
    ./build/fteqw -nohome -basedir "build/modeldata/$case" -quake -game qw \
        -window -width 800 -height 600 -gpu_debug +vid_renderer sdlgpu \
        +exec gpu-test.cfg > "build/modeldata/$case.log" 2>&1
done
python3 tools/gpu_model_textures.py check
```

Game data and generated images stay in the ignored build directory. Preparation
requires `build/all/fteqcc` (or `--qcc`), and image checks require Pillow.

macOS Metal validation passed all four cases. Copies of the reported rocket
launcher TGA and quad-damage PNG also rendered correctly after this lookup fix.
Vulkan runtime validation remains pending.

## Scene-only gamma regression

`tools/gpu_gamma.py` prepares isolated owned-game data and runs pixel checks
for whole-image versus scene-only correction, opaque and translucent overlays,
two successive paints of the same CSQC offscreen texture, SDR and HDR scene
buffers, live toggling, video restart, menu text, console-only rendering,
legacy gamma configuration, and saving the new setting. The fixture and outputs
are separate from the original Quake installation.

```sh
python3 tools/gpu_gamma.py prepare /path/to/Quake --out /tmp/fte-gamma-test
python3 tools/gpu_gamma.py run --out /tmp/fte-gamma-test
```

Use a new output directory for preparation. The run enables SDL GPU validation
and writes screenshots, `gamma.log`, and `gamma-results.json` there. Metal was
tested locally; Vulkan runtime validation still requires Windows/Linux hardware.

## Panini projection

Select **Options → View Options → View Projection → Panini**, or enter `r_projection 6`.
`r_projection 0` restores Regular. Only those two choices appear in the menu;
the older projection enums, shaders, and renderer implementations remain in
the source tree with their original numeric values for reference.

The SDL3 GPU implementation uses standard Panini with projection distance D=1,
following the [Pannini projection equations](https://www.mdpi.com/1424-8220/22/1/197).
Each 3D view is rendered once into a cached texture, then an inverse projection
pass maps it to the screen before drawing the HUD and menus. No-world 3D
model previews keep their normal perspective projection. Split views and
CSQC offscreen views have separate source textures, including HDR formats.
Gamma, bloom, and FXAA still run through the usual presentation path.

The implementation follows the normal FOV setting and FOV mode, capped at 170°
for the perspective source. It preserves horizontal coverage and fits the
projection within that source: the center is magnified and some vertical
coverage is cropped. Objects near the edges stretch less horizontally, while
horizontal lines away from the horizon can curve. It is most apparent at wide
FOVs. It does not provide a 180°/360° panorama or use the old cubemap renderer.
Regular does not allocate new projection targets or run a projection pass.

Panini quality controls are directly below **View Projection** in **View
Options** (`menu_view` in either Quake 1 or Quake 3/OpenArena).

| Menu setting | Cvar | Default | Behavior |
| --- | --- | --- | --- |
| Panini Resolution | `r_panini_scale` | `1.25` | Source width/height multiplier, clamped to 1–2. A value of 2 requests four times the native pixel count. |
| Panini Filter | `r_panini_filter` | `1` | 0: original bilinear reconstruction; 1: bicubic reconstruction in magnified areas and anisotropic mip filtering in reduced areas. |
| Panini Sharpening | `r_panini_sharpen` | `0.2` | Strength from 0–1; zero disables sharpening. Local overshoot is limited, and sharpening fades out in reduced areas. |

Settings apply immediately, are archived with `cfg_save`, and affect only the
Panini 3D view. HUD/menu rendering and Regular projection are unaffected. Use
resolution 1, Bilinear, sharpening 0 to reproduce the original Panini path.
For a less expensive intermediate setting, use resolution 1 with Bicubic.

Source level-zero allocation is limited to 16 million pixels and 8192 pixels
per axis, keeping its aspect ratio within rounding to whole pixels. Native
views already above those limits are not reduced. Cached color/depth targets
are reused between frames; Panini adds no extra world views when changing quality or FOV. Mip levels require additional color memory and are generated
only for Bicubic mode. If a larger source cannot be allocated, the renderer
reports it and falls back to native size, without retrying every frame at the
same requested size. `gpu_info` reports actual source/output dimensions,
filter and sharpening, including a capped or fallback resolution.

The bicubic kernel groups its middle weights to use nine bilinear reads instead
of sixteen point reads. Regions reduced by the warp use mip filtering instead
of that kernel, and explicit gradients keep mip selection stable. Sharpening
preserves HDR highlights. Higher source resolutions still increase GPU work:
1.25 requests 56% more source pixels, while 2 requests 300% more, before caps.

At actual horizontal FOVs of 150°, 160° and 170°, the current projection enlarges
source pixels at the center by roughly 2.4, 3.4 and 6.2 per axis. These controls
improve detail, but cannot fully undo the sampling loss at extreme FOVs within
a modest pixel budget. FOV mode/aspect ratio can make the actual horizontal
angle differ from the console's `fov` number.


To test with owned Quake data, use a new output directory:

```sh
python3 tools/gpu_panini.py prepare /path/to/Quake --out /tmp/fte-panini-test
python3 tools/gpu_panini.py run --out /tmp/fte-panini-test
```

The runner checks rendered pixels against independently constructed Panini
rays at 90°, 140°, and 170° horizontal FOV, SDR/HDR, split views, offscreen
rendering, reflective/refractive liquids, 3D model previews, HUD colors,
scene-only gamma, video restart, saved quality settings, and scaled split/offscreen/water views.
Screenshots and results remain separate from the original game installation.
Allocation limits (including invalid cvar values) and mip-count boundaries are
checked under ASan/UBSan:

```sh
python3 tools/panini_tests.py
```

To compare center detail with an independently projected, higher-resolution
perspective reference at 150° and 170°, and record native-backend frame timings:

```sh
python3 tools/gpu_panini_quality.py prepare /path/to/Quake --out /tmp/fte-panini-quality
python3 tools/gpu_panini_quality.py run --out /tmp/fte-panini-quality
```

The quality runner uses small windows so that its reference fits the display,
then switches to desktop fullscreen for timing. It compares restored settings
as well as filtering, source resolution, default settings and maximum quality,
and saves `quality-results.json`. A display/presentation cap can conceal GPU
cost; interpret frame timings together with the acquisition timings in the log
and profile demanding maps at your playing resolution. This is not a promise
of a particular gameplay frame rate.

Metal runtime validation passed; Vulkan shaders are compiled and checked
with `spirv-val`, but Vulkan runtime validation requires Windows/Linux hardware.


## OpenArena lighting, FOV and shotgun smoke checks

The OpenArena `controls` profile checks real map lighting versus `r_fullbright 1`,
restoration, console FOV changes through 175, zoom, menu rendering and saved FOV.
Use owned OpenArena 0.8.8 data and a new isolated output directory:

```sh
python3 tools/gpu_openarena.py prepare /path/to/OpenArena --profile controls --out build/oa-controls
python3 tools/gpu_openarena.py run --profile controls --out build/oa-controls
python3 tools/q3_fov_tests.py
```

The focused FOV test compiles the actual plugin adjustment with Clang and
ASan/UBSan, covering zoom interpolation, aspect ratio, intermissions, UI scenes
and server restrictions. The compatibility adjustment extends the traditional
[cgame FOV clamp](https://github.com/OpenArena/gamecode/blob/main/code/cgame/cg_view.c)
without changing the game QVM or player movement.

The sprite test can also load the installed OpenArena shotgun smoke material.
It compares full, half and quarter alpha, then checks for an empty background
after the smoke disappears. Both the shader and texture come from the supplied
PK3s; original game files are only read:

```sh
python3 tools/gpu_sprites.py prepare /path/to/Quake --openarena /path/to/OpenArena --out build/oa-smoke
./build/fteqw -nohome -basedir build/oa-smoke -quake +exec gpu-test.cfg
python3 tools/gpu_sprites.py check --out build/oa-smoke --log /path/to/engine.log
```

Capture engine stdout to the log path when running the sprite fixture. For a
Windows multi-configuration build, use `build/Release/fteqw.exe`. Sprite results
include `shotgun_smoke_contrast_ratios`; no OpenArena assets are included in the
repository.

## Quake 3 / OpenArena skies

Scripted Quake 3 clouds use their `skyParms` cloud height and the Quake 3
angular projection onto a curved cloud layer. The camera-centered mesh uses
eight subdivisions per cube face, with cached coordinates for its height.
Each material stage keeps its own texture, blending, color generation and
`tcMod` animation; rotating stages use the parser's turns-per-second units.
Static six-face skyboxes remain static unless their material specifies animation.

Sky visibility masks write BSP depth without painting brush textures over the
projected sky. They use the original BSP entity transform, while generated sky
meshes render from inside the sky volume. `r_fastsky` and `r_skybox` retain their
existing controls. Quake 1's layered skies and native cube-sky path are preserved.

The cloud projection follows [Quake 3's sky coordinate calculation](https://github.com/ioquake/ioq3/blob/master/code/renderergl1/tr_sky.c)
and [skyParms height parsing](https://github.com/ioquake/ioq3/blob/master/code/renderergl1/tr_shader.c).

```sh
python3 tools/q3_sky_tests.py
python3 tools/gpu_openarena.py prepare /path/to/OpenArena --profile skies --out build/oa-skies
python3 tools/gpu_openarena.py run --profile skies --out build/oa-skies
```

The source-helper test uses Clang with ASan/UBSan to check projection geometry,
cloud heights/cache changes, clipped mesh bounds, scrolling order and rotation
speed. The GPU profile uses owned OpenArena data plus isolated diagnostic BSP
material substitutions and a generated coordinate texture. It checks the
projected texture coordinate at the zenith, changes cloud height and restores
it, observes stock cloud animation, switches fast sky, and checks a static
skybox and video restarts. It never changes the original game data.

## Quake rerelease MD5 checks

The existing SDL3 GPU skeletal path renders rerelease MD5 models and their
indexed skins. The owned-data harness checks every base-game skeleton/animation header,
representative textured poses, lighting, original-model fallback, video
restart, and campaign save/load. See [QuakeRemaster.md](QuakeRemaster.md) for
commands, the Mac/Metal validation record, and remaining optional builtins.

MG3 model checks can be prepared with `tools/gpu_remaster.py prepare` and
`--model-game mg3`. They include the supplied animated MDL fallback for the
incompatible rocket-ogre MD5 pair, alongside compatible MD5 monsters/weapons.
See [QuakeRemaster.md](QuakeRemaster.md#mg3-rocket-ogre-asset-fallback) for the
asset limitation and reproduction steps.
