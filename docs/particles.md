# Fire, ash and smoke on the original maps

After [extracting the original client](archives.md), run these commands from the repository root.

```sh
python3 tools/particles.py
python3 tests/test_particles.py
```

The converter reads `SA-RE` under the extracted client and writes under `build/assets`. Use `--content` and `--out` for other locations. The test rebuilds into a temporary directory and compares the image bytes with the original texture exports.

## Placements

Each map's `Emitter` actors point to a particle component with a template in `Level_FX_01.upk` or `Level_FX_02.upk`. The converter retains auto-starting, visible, looping sprite layers from the first Cascade LOD. It uses the actor transform, including nonuniform scale, the component's detail level, maximum draw distance and named parameters. An actor may produce several effects.

| Map | Actors with flames | Actors with smoke or steam |
| --- | ---: | ---: |
| 3Supply | 0 | 6 |
| ASupply | 15 | 10 |
| CastleTown | 0 | 0 |
| CrossCounter | 2 | 2 |
| Duo | 0 | 0 |
| First_5min | 17 | 16 |
| Lobby | 22 | 18 |
| MGarden | 0 | 1 |
| Mansion | 6 | 0 |
| NigerDelta | 4 | 0 |
| RadarSite | 7 | 5 |
| Salvatore | 22 | 13 |
| StormVill | 5 | 4 |
| WareHouse | 0 | 4 |
| Waterfall | 0 | 1 |
| WaveDefence | 4 | 1 |

The 139 distinct placements include 104 with fire and 81 with smoke or steam. Some supply only ash. The original Duo and 3Supply fire components have `bAutoActivate=False` and require triggers. Warehouse's four covered placements use chimney smoke or steam.

For example, `Final_Lobby_Art.umap` actor 213 references `Level_FX_01.Fire.P_LV_SubUV_Fire_02_Param`. Its position is approximately (−2754.96, −752.21, 1171.03). Its uniform scale 0.5 multiplies the three scale components of approximately 1.27309. The first active fire layer is emitter export 24663. The component overrides `Fire-Rate` and `Fire-Lifetime` with 1. The two parameter distributions map these values to 20 births per second and a lifetime of 0.5 seconds.

## Original materials

The converter checks the texture nodes of each supported `Env_FX_01.upk` material. It exports 19 full-resolution DXT1 or DXT5 top mips to `particles/<texture export>.rgba`. Each file contains two little-endian 32-bit dimensions and tightly packed RGBA8 pixels.

| Material exports | Texture exports | Usage |
| --- | --- | --- |
| 109, 110 | 2910, 2911, 2849, 2850 | Four independent flame masks across each sheet, scrolling RGB noise and a distortion mask |
| 126 | 2912 | 4 × 4 fire sequence, red channel for brightness and opacity |
| 38, 39 | 2861, 2863, 2803, 2811, 2812 | Panning noise on fire and smoke masks |
| 40 | 2813, 2812, 2823 | Additive tiling flame, noise and flare |
| 102 | 2886 | Four ash images |
| 98 | 2864, 2870 | Steam, interpolating the first red channel and second alpha channel |
| 114, 115, 116, 130, 131 | 2894, 2895, 2897, 2908 | Smoke sequences using 8 × 4 or 4 × 4 sheets |

Each map has a `particles.txt` beside `warehouse.bin`. The first line contains `PS01`, material count and sprite count. The material table pairs each material export with up to four texture exports in sampler order, padding with zeros. Every sprite row begins with 22 numbers. They give the map actor and emitter export, material, grid dimensions, velocity alignment, detail level, draw range, initial position, velocity, acceleration, lifetime, repeat period, time offset, rotation and angular speed. Thirteen equally spaced age samples follow. Each has two sizes, RGB, alpha, SubUV frame and four dynamic material parameters.

## Playback and limits

The renderer sorts visible particles back to front, tests scene depth and preserves depth for later actors. High and medium effects show the corresponding detail levels, low shows the basic layers and lowest disables the pass. Maps without a particle table still load. For a visual check, inspect the burning car and asphalt in Lobby, the wrecked helicopter in CrossCounter, the fireplace in Mansion or the barricades in Salvatore.

Placement, texture data and the source distribution keys come from the supplied client. The 4,441 generated sprite records use repeatable random samples staggered at each layer's spawn rate. They repeat over a finite period. The renderer interpolates sampled curves linearly, estimates emitter motion with constant acceleration and approximates material calculations in a low-dynamic-range framebuffer. Material 40 uses the cheaper noise branch. Script activation, bursts, collision, orbit, attached skeletal motion, volumetric smoke, exact HDR blending, scene-depth fading and particle lights remain outside this implementation. The [height fog pass](lighting.md) uses the underlying scene depth.
