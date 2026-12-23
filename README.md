# FTEQW Delta

[FTEQW Delta](https://github.com/PanucciMetalhead/FTEQW-Delta) is a fork of [fte-team/fteqw](https://github.com/fte-team/fteqw), based on upstream commit
`f937b9d88` (revision 6729). The desktop client uses SDL3 for windowing,
input, controllers, audio, and GPU rendering. It explicitly selects **Vulkan
on Windows and Linux** and **Metal on macOS**. Supported targets are native
desktop applications for these three platforms.

The OpenGL renderer and its platform context implementations have been removed.
CMake builds one desktop GPU renderer, `sdlgpu`. The dedicated server and the
engine's game, network, map, model, particle, and QuakeC systems are retained.
Some shared rendering helpers keep their upstream `engine/gl` paths; these
helpers do not implement an OpenGL backend. Native HTTP/HTTPS downloads,
WebSocket connections, and ICE networking remain available; see
[Networking.md](documentation/Networking.md) for transport settings and tests.

The project combines the native renderer with C17 modernization, network
robustness fixes, compiler improvements, and menu usability improvements.
The executable remains `fteqw` and the compiler remains `fteqcc`; existing
launch scripts, plugins, configuration files, and protocol identifiers keep
their established names.

Build and run:

```sh
git clone https://github.com/PanucciMetalhead/FTEQW-Delta.git
cd FTEQW-Delta
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target fteqw --config Release --parallel
./build/fteqw -basedir /path/to/Quake -quake
```

Requires SDL **3.4 or newer**, CMake, and a C/C++ compiler. See
[building](documentation/Building.md), [dependencies](documentation/Dependencies.md),
and [renderer controls and validation](documentation/SDL3-GPU.md).
Optional [MIDI music playback](documentation/MIDI.md) uses FluidSynth and the
MIT-licensed FluidR3 GM SoundFont, with verified release packaging and support
for user-selected SoundFonts.
Warning audits and expanded sanitizer checks are documented in
[SafetyChecks.md](documentation/SafetyChecks.md).

Quake 1 maps can use [sector lighting](documentation/SectorLighting.md)
to light rooms without baking lightmaps. Set `r_sectorlighting 1` to enable
`light_sector` brush volumes or `2` to combine them with baked lighting.
The guide includes a playable demo and QuakeC lightstyle examples.

Owned Quake rerelease content, including Dawn of the Machine (`mg3`), MD5
models, portable-install detection and repeatable campaign/model checks are covered in
[QuakeRemaster.md](documentation/QuakeRemaster.md).

An opt-in [Jolt rigid-body plugin](documentation/JoltPhysics.md) is available
for QuakeC mods, including primitive/convex/compound props, six joint types and experimental
`.doll` skeletal rigs, with hinge2 suspension controls and mixed animated/passive
bones and fractional collision-aware animation motors for mod authors. An optional
legacy point-anchor mode supports older FTE/ODE joint definitions. Native and
extended legacy saves preserve props, live rigs, skeleton poses, animation
controls and original joint reference frames. Humanoid checks
cover original test assets and an optional
owned remaster soldier. Engine-controlled brush lifts, doors and rotating geometry
interact with Jolt props and rigs; classic movement stays in the engine.
Independent client-side QuakeC worlds are covered by original headless fixtures
and optional native GPU captures.

[Rockfall](games/jolt-range/README.md) is a playable Jolt tutorial built on
Arcane Dimensions. It walks through projectile knockback, articulated grunt
ragdolls, and destructible boulders on a continuous slope.

The [console command and cvar reference](documentation/console_commands.md) covers
Quake 1 and Quake 3/OpenArena, including shared settings, game-specific behavior,
and client/server availability.
For Quake 1 weapon preselection, priority binds, and automatic weapon hiding
similar to ezQuake, see the [weapon-script guide](documentation/WeaponScripts.md).

For game and total-conversion development, see
[Writing Your progs.dat](documentation/writing_progs.md) and the
[FTEQCC compiler manual](documentation/FTEQCC.md).

See the [KVX model guide](documentation/Tools.md#kvx-voxel-models) for native
voxel loading and the animated grid room preview.

For custom Quake maps, see the [texture and packaging guide](documentation/MapTextures.md).
It covers WAD/BSP fallbacks, true-color PNGs, animated and switchable textures,
fullbright masks, transparency, and single-file PK3 distribution.

Graphics controls remain available through the in-game Options menus and console.
Built-in graphics presets default to crisp pixel filtering. The engine menus offer
F1 setting help and a 15-second Keep/Revert confirmation for display changes;
see [renderer controls](documentation/SDL3-GPU.md#menu-usability).
Normal mapping, realtime lighting and shadows, specular and offset mapping, bloom,
HDR framebuffers, FXAA, and reflective/refractive water have independent controls. Game data and normal/specular
replacement textures are supplied by the player and are not included here.

The SDL3 GPU backend caches immutable world geometry, uses clustered forward
lighting, culls shadow casters per light/cubemap face, and builds bloom through
a downsample/upsample pyramid. Experimental `gpu_shadowcache 1` reuses eligible
static world shadow faces, with moving casters and cutouts redrawn as needed.
It defaults to off and has been validated locally on Metal.
See the [comparison with the previous renderer](documentation/SDL3-GPU.md#differences-from-the-previous-renderer)
for algorithm changes, visual differences, reference controls and measured results.

Optional [texture streaming](documentation/SDL3-GPU.md#experimental-texture-streaming)
reduces GPU texture memory by keeping the mip levels currently needed by visible
surfaces. It supports embedded map textures and external replacements, and is
disabled by default. See the [map-author guide](documentation/MapTextures.md#texture-streaming)
for asset requirements, packaging and a repeatable quality/memory comparison.

This is an active renderer migration. The validation record and remaining feature
work are listed in [SDL3-GPU.md](documentation/SDL3-GPU.md); upstream-wide visual
compatibility is not yet established.
Upstream binary self-updates are disabled for this fork. Package downloads use
[signature-based trust](documentation/PackageTrust.md), with no automatic
mirror/TLS exception.

FTEQW and the new engine code retain the GNU GPL version 2 or later. See
[LICENSE](LICENSE) and [upstream credits](documentation/Credits.md).
