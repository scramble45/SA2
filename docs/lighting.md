# Baked lighting and height fog

The renderer uses baked lightmaps from the supplied Warehouse level. Each mapped actor keeps its own lighting, including instances that share a mesh. The data comes from the original level. The conversion into an RGB multiplier approximates the UE3 shader.

## Build and inspect

After [extracting the game](archives.md), run `python3 tools/warehouse.py` to build the map and lighting together. This updates the lightmap texture coordinates in `warehouse.bin` alongside `light.rgb`. The map builder needs NumPy and Pillow.

For a separate inspection, these commands generate a raw image and a JSON list of placed lights and fog, then check the bindings and atlas packing.

```sh
python3 tools/lighting.py --output work/lighting/light.rgb --inventory work/lighting/lights.json
python3 tests/test_lighting.py
```

The image has 4,096 × 4,096 pixels, three unsigned bytes per pixel in RGB order, with no header. The material shader multiplies each diffuse texel by twice the sampled RGB value. An unused patch at value 128 supplies neutral lighting for actors without a 2D binding.

## Bright surfaces

With High or Medium lighting, the map, remote actors, fire and smoke render into an RGBA16F texture with a separate depth buffer. The material shader keeps values above 1 on sunlit surfaces, uses the original lightmap UVs and preserves the diffuse alpha for foliage. The post-process pass samples those textures directly. The first-person weapon and HUD draw after this pass. Low and Lowest lighting, or a driver without a usable floating-point target, use the original eight-bit path.

For the brighter channels the renderer uses the filmic curve in Epic's [UE3 color grading guide](https://docs.unrealengine.com/udk/Three/ColorGrading.html) and the map's `Scene_TonemapperScale`. The curve blends in from 0.45 to 0.84 in display space to preserve dark detail on Salvatore. These thresholds are a reconstruction choice. The baked atlas and fire textures still use an approximate gamma convention. This is an internal rendering change and works on a standard monitor.

`make check-render` verifies two different light values above white remain distinct, the original viewport returns after rendering, brightness works after tone mapping and lower settings fall back. It also checks a spawn view for each team on all 13 maps and saves `build/captures/spawn-<code>-<team>.ppm`.

## What the packages contain

The [archive report](archives.md) records the outer package evidence. These findings come from reading the extracted maps directly with the [level reader](level.md).

| Level | SHA-256 |
| --- | --- |
| `Final_WareHouse_ArtData.umap` | `87d6943a1eaae874c42d832e9366989f648b64f5918d0f31b99b36c2dda8480a` |
| `Final_WareHouse_ArtEnv.umap` | `5fb7e1f91ea203d0f0e7b42cb397eb59c7534298d384362e6a9f9596f91b4307` |

* Of 933 static mesh actors in ArtData, 927 have a 2D lightmap on the first level of detail. The remaining six are light shafts. Four have vertex lighting and two have no lightmap. The renderer handles the shafts separately as effects.
* Each 2D binding identifies a pair of DXT1 textures named `NormalizedAverageColor` and `DirectionalMaxComponent`, two RGB coefficient scales, a 2D coordinate scale and a 2D bias. There are 53 texture pairs. All 927 corresponding meshes select lightmap UV channel 1, the second UV set.
* For example, ArtData actor export 2067 places the main concrete floor. Its texture indices are 711 and 658. Scale 0.498046875 and bias 0.5009765625 on both axes select a 512 × 512 tile with a one-texel border in a 1,024 × 1,024 texture.
* The atlas preserves each tile's original dimensions and border. All tiles together occupy 12,715,968 pixels. The tests check for overlap and verify the floor scale.
* All 304 shadow bindings point to the dominant directional light from ArtEnv actor 21, component 22. The shadow textures are single-channel distance maps. The raw light GUID in file order is `976f5b95a3647e479ee9ea9e8a54f94b`.
* The optional inventory includes 118 point lights, 25 spotlights, four directional lights, one dominant directional light, 110 generated mesh area lights and one height fog actor. It records raw Unreal positions and rotations, RGB colors converted from BGRA bytes, brightness and other component settings. Omitted defaults follow `Engine.u` exports 8427, 8584 and 8611. A null `built_flag` means no explicit flag was serialized.

## Rendering limits

The conversion interprets coefficient bytes with gamma 2.2 and combines the three directional components at equal weights, corresponding to a flat tangent-space normal. It estimates sunlight from the dominant light's color and elevation. The shadow transition uses byte values 120–135 around the midpoint of the distance map. These are renderer choices. The original shader response, normal-mapped specular lighting, exposure and post-processing have not been reproduced exactly.

The inventory describes scene actors and does not apply them a second time to the baked illumination. The atlas does not supply dynamic shadows for moving players.

## Per-pixel atmosphere

The client now composites fog over the world and actors before drawing the first-person weapon and HUD. Epic describes the full-screen pass, the constant-density layer and the two hemispheres of exponential fog in its [UE3 Height Fog guide](https://docs.unrealengine.com/udk/Three/HeightFog.html). Three shader records in the supplied `SA2Game/Content/GlobalShaderCache-PC-D3D-SM3.bin` establish the calculations for this game.

| Shader | Constant-table byte offset | Recovered behavior |
| --- | ---: | --- |
| `THeightFogVertexShader<1>` | 1460991 | Relative layer heights and screen-to-world direction |
| `FOneLayerFogPixelShader` | 1457771 | Ray fraction inside the layer, start and extinction distances, base-two transmittance |
| `TExponentialHeightFogPixelShader<MSAASF_NoMSAA>` | 1458881 | Height integral, radial start distance, opacity ceiling and directional color |

The renderer reconstructs camera depth from the actual projection matrix. This accounts for the Lobby camera's 105-unit near plane and the ordinary two-unit gameplay near plane. The camera transform gives the world vertical and the direction toward the dominant light in view space. A missing directional light falls back to world up. Pixels at clear depth retain the supplied sky.

The constant-density maps are CrossCounter, Lobby, StormVill and WareHouse. Only the part of the sight line below the fog plane contributes. For the other 12 maps the shader uses the height integral `(1 - exp2(-h)) / h`, where `h` is the vertical displacement times the height falloff. The horizontal limit is `ln(2)`. Scattering blends between two colors, with equal weights at `LightTerminatorAngle`.

The [environment table](settings-evidence.md) carries one color per level. `Environment` supplements it with the other color, both brightness factors and the terminator angle from the same fog components. Only Salvatore stores the light-facing color first. The First_5min source package is named `Final_F5min_ArtEnv.umap` and stores the opposite color first in the table. The shader constants prepared by UE3's native code are unavailable. Density normalization, conversion of the angular midpoint to an exponent, gamma 2.2 for color mixing and handling of transparency are approximations. Translucent [fire and smoke](particles.md) share the depth of the opaque surface behind them.

These checks verify the supplemental values against all 16 map packages, identify the original shader records and exercise GLSL with known depths, camera heights and all four graphics presets.

```sh
python3 tests/test_fog_source.py
g++ -std=c++17 -O2 -Iserver -Iclient tests/lighting.cpp -o build/test-lighting $(sdl2-config --cflags --libs) -lGL
(cd build && SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 ./test-lighting)
```

## Lighting moving meshes

Epic's [UE3 Lightmass character lighting](https://docs.unrealengine.com/udk/Three/Lightmass.html#Character%20lighting) describes dense indirect samples above walkable surfaces and a second coarse grid. The shipped SA2Pawn declares a DynamicLightEnvironmentComponent at line 29. Run `python3 tools/light_volume.py` after extracting the game. This creates a `light-volume.bin` next to each static atlas. Older packs still use constant mesh lighting.

In the supplied 870/109 Level exports, the lighting array ends 73 zero bytes before the export boundary. The converter validates the enclosing box, count and sample size together. It ignores the duplicate object-only sublevel bake found across three maps. Warehouse ArtData export 640 has 2,965 samples with radius 282.84. The three Salvatore art levels and persistent grid together have 2,883. The LV01 header stores the count and the dominant directional light's linear RGB intensity. Each 33-byte record contains XYZ, radius, two direction pairs, three packed color values and a shadow flag.

Characters, bodies and first-person weapons now sample the volume in world space. Nearby probes contribute by squared distance inside their radius, favoring fine probes over the broad grid. All 202 installed PvP spawns had coverage at 70 units above the floor. SA2Game.u export 4716 points to MyLightEnvironment (12438), which enables bSynthesizeSHLight and disables boolean environment shadowing. Engine.u export 5499 enables directional light synthesis. DynamicLightEnvironmentComponent lines 99–112 describe the separate roles of the primary light and the secondary spherical harmonic (SH) light.

On High and Medium, each probe contributes both directional colors to nine RGB coefficients before interpolation. The three-band approximation follows [Ramamoorthi and Hanrahan](https://graphics.stanford.edu/papers/envmap/). For the cosine t between a surface normal and an incoming direction, the kernel is `3/32 + t/2 + 15t²/32`. The shader transforms the pixel normal into the probe frame, adds ambient, clamps negative indirect intensity and adds visible sunlight and explosion lighting in linear space. The output returns to display space for the existing materials. This retains secondary lighting from opposing directions even when their mean direction vanishes. The [UE3 reference](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Development/Src/Core/Inc/SHMath.h#L7-L8) uses three bands. We chose the preset cutoff.

The reference build 10897 and the SA2 packages agree on the probe record layout. [PrecomputedLightVolume.cpp](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Development/Src/Engine/Src/PrecomputedLightVolume.cpp#L89-L114) applies character brightness and contrast per probe. Directional intensity scales by brightness times contrast and ambient by brightness divided by contrast. The flag selects either lit or shadowed settings from the persistent map's WorldInfo. Engine.u export 10421 supplies 1 for missing entries. Warehouse sets lit brightness to 1.7 and shadowed brightness to 3. CrossCounter sets both shadowed factors to 1.5. The tests read all 16 maps and compare all four values. Free grenades bypass the character adjustment.

The [ambient basis](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Development/Src/Core/Src/SHMath.cpp#L215-L230) and [diffuse transfer](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Engine/Shaders/SphericalHarmonicCommon.usf#L88-L110) give a factor of 1/4 for unit diffuse power. The [RGBE scale](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Development/Src/Core/Src/Color.cpp#L127-L143) and [radius weighting](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Development/Src/Engine/Src/PrecomputedLightVolume.cpp#L270-L297) match our existing decoder.

On Low and Lowest, the renderer interpolates each of the two baked directions independently, weighting orientation by luminance. The shadow flag affects a third source, the dominant sun. Each RGB channel shares its available display range among these sources in proportion to their linear intensities. This preserves the peak when all three illuminate the same side. A quarter of the indirect intensity contributes to ambient fill. The face shader evaluates highlights separately, and the first-person view rotates both baked directions and sunlight into weapon space.

SA2-specific material overrides, primary light synthesis, transitions and display-space shading still need comparison with the original renderer. This does not reproduce UE3's full light environment or per-pixel dynamic shadowing.

### Local lights on players

Run `python3 tools/light_volume.py` to generate an optional `actor-lights.bin` beside each `light-volume.bin`. Older packs retain their existing probe and sunlight response. High and Medium lighting add static point and spot lights to the spherical harmonic lighting on players, bodies and first-person weapons. The level's baked surfaces already include these lights and receive no additional pass.

The UE3 reference [updates static lights separately from indirect probes](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Development/Src/Engine/Src/DynamicLightEnvironmentComponent.cpp#L775-L874) and [uses the CompositeDynamic channel for moving actors](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Development/Src/Engine/Src/DynamicLightEnvironmentComponent.cpp#L1801-L1906). The converter reads the enabled and compositing flags, light transform, radius, colour, brightness, falloff, cone angles and shadow settings. The 16 supplied levels contain 2,466 eligible sources, including 28 in Warehouse, 16 in Monkey Garden and 176 in Salvatore. Warehouse export 375 has compositing disabled on its lighting channel. Spot 630 points straight down with inner and outer angles of 50 and 60 degrees.

The client interpolates between samples over 0.2 seconds, using the update interval on SA2Pawn's light environment. A single ray per shadowed light checks the opaque map triangles. To bound frame time, the client tests up to four of the strongest shadowed sources per actor and reserves eight rays per frame for remote players and four for the first-person view. An actor whose query exceeds the remaining budget retains its previous sample until another frame. Nearby unshadowed lamps require no ray. The visibility budget, attenuation curve and interpolation are approximations. Moving occluders and per-pixel self-shadowing remain unsupported.

### Weapon optics

Run `python3 tools/optic_glass.py` and `python3 tools/optic_probes.py` after extracting the original game data. The two converters read the shared lens normal and coating masks and the 604 authored scene captures in the 13 playable maps. The private data consists of one `optic-glass.bin` and one `optic-probes.bin` per arena. The RGBM decoder and cube orientation are shared with water. Each map loads only its own captures at 64 pixels per cube face.

The TRG21, Dragunov, PSG1, SSG69 and WinchesterM73 use dedicated glass sections. The renderer reconstructs their tangent frames, curves the reflection using Lens_N, and samples in world space. Nearby captures blend as the viewer or weapon moves. The lens combines the two coatings on the visible surface. It approximates the material graph and volume transitions. These are static captures, so moving players and new explosions do not appear in them.

The M4A1 and CM901 use the same environment on translucent glass. Reflections fade during aim and the dot stays on the camera ray. The magnified sniper view still uses the separate full-screen scope. Older data and lobby previews use a directional fallback. Run `make check-render` to exercise camera rotation, movement between probes, the fallback and both projected reticles.
