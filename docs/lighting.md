# Warehouse baked lighting

The renderer uses baked lightmaps from the supplied Warehouse level. Each mapped actor keeps its own lighting, including instances that share a mesh. The data comes from the original level. The conversion into an RGB multiplier approximates the UE3 shader.

## Build and inspect

After [extracting the game](archives.md), run `python3 tools/warehouse.py` to build the map and lighting together. This updates the lightmap texture coordinates in `warehouse.bin` alongside `light.rgb`. The map builder needs NumPy and Pillow.

For a separate inspection, these commands generate a raw image and a JSON list of placed lights and fog, then check the bindings and atlas packing.

```sh
python3 tools/lighting.py --output work/lighting/light.rgb --inventory work/lighting/lights.json
python3 tests/test_lighting.py
```

The image has 4,096 × 4,096 pixels, three unsigned bytes per pixel in RGB order, with no header. The fixed-function renderer multiplies each diffuse texel by twice the sampled RGB value. An unused patch at value 128 supplies neutral lighting for actors without a 2D binding.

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

## Lighting moving meshes

Epic's [UE3 Lightmass character lighting](https://docs.unrealengine.com/udk/Three/Lightmass.html#Character%20lighting) describes dense indirect samples above walkable surfaces and a second coarse grid. The shipped SA2Pawn declares a DynamicLightEnvironmentComponent at line 29. Run `python3 tools/light_volume.py` after extracting the game. This creates a `light-volume.bin` next to each static atlas. Older packs still use constant mesh lighting.

In the supplied 870/109 Level exports, the lighting array ends 73 zero bytes before the export boundary. The converter validates the enclosing box, count and sample size together. It ignores the duplicate object-only sublevel bake found across three maps. Warehouse ArtData export 640 has 2,965 samples with radius 282.84. The three Salvatore art levels and persistent grid together have 2,883. The LV01 header stores the count and the dominant directional light's linear RGB intensity. Each 33-byte record contains XYZ, radius, two direction pairs, three packed color values and a shadow flag.

Characters, bodies and first-person weapons now sample the volume in world space. Nearby probes contribute by squared distance inside their radius, favoring fine probes over the broad grid. All 202 installed PvP spawns had coverage at 70 units above the floor. The packed color interpretation, direction reconstruction, interpolation and reduction to one diffuse direction plus ambient are approximations. This does not reproduce UE3's full light environment or per-pixel dynamic shadowing.
