# Level art from the supplied client

Run these commands from the project root with a [local game directory](archives.md) available. The builders need Python 3, NumPy and Pillow. The first command handles [WareHouse](lighting.md), which keeps its original output path. The next two build and check all 15 other directories under `SA-RE/Umap`.

```sh
python3 tools/warehouse.py
python3 tools/map_art.py
python3 tools/map_art.py --check
python3 tools/water.py
```

For a smaller build, append specific directory names to the last two commands, for example `python3 tools/map_art.py MGarden Lobby`. Use `--content` and `--output` to override the defaults. Each alternate map gets its own `build/assets/maps/<name>/` directory. The builder stages three files in a temporary directory, then replaces each file in place. Rebuild between game sessions so a loader sees the matching geometry and atlas.

* `warehouse.bin` contains the WH02 render data. After four bytes of magic, each batch stores four little-endian unsigned 32-bit values for render pass, vertex count, width and height. The RGBA8 image comes next, followed by triangle vertices with ten little-endian floats each. Those floats encode world position, normal, texture UV and atlas UV.
* `light.rgb` contains a 4096 × 4096 RGB8 texture. The level builder downsamples the largest regions as needed to fit in one atlas. Across all 15 maps this took 107 reductions. Meshes without a usable lightmap sample a neutral region.
* `warehouse.json` records each placement's source package, component export, actor, asset path, world matrix and lightmap status. Every section includes its draw pass, material, texture reference, vertex count and byte offset in the binary. The report also identifies missing pixels and unresolved materials.

The checker reads the stream in blocks and verifies batch dimensions, counts, section offsets, finite vertex data, atlas size and atlas UV range. In this revision it verified 22,442 placements and 11,613,737 triangles. The three files per map total 4.80 GiB. Collision, navigation and game rules are separate. A scene appearing in this list only establishes that its art was exported.

| Directory | Placements | Triangles | Lightmaps | Sections with fallback color | MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| 3Supply | 1,932 | 967,177 | 1,873 | 2 | 403.5 |
| ASupply | 1,329 | 789,414 | 1,289 | 2 | 369.3 |
| CastleTown | 1,129 | 821,262 | 1,118 | 6 | 326.1 |
| CrossCounter | 904 | 554,707 | 883 | 4 | 265.6 |
| Duo | 1,443 | 802,281 | 1,420 | 0 | 250.2 |
| First_5min | 4,713 | 2,404,945 | 4,564 | 13 | 667.7 |
| Lobby | 72 | 112,280 | 51 | 7 | 85.4 |
| MGarden | 1,686 | 445,845 | 232 | 1 | 150.5 |
| Mansion | 934 | 501,083 | 931 | 8 | 287.7 |
| NigerDelta | 1,242 | 648,612 | 1,182 | 3 | 339.0 |
| RadarSite | 1,711 | 700,620 | 1,645 | 9 | 375.5 |
| Salvatore | 1,509 | 789,280 | 1,479 | 3 | 331.0 |
| StormVill | 1,817 | 851,717 | 1,784 | 0 | 453.9 |
| Waterfall | 1,159 | 783,219 | 1,067 | 0 | 385.1 |
| WaveDefence | 862 | 441,295 | 839 | 7 | 229.6 |

## How the art was recovered

The package reader follows each visible static mesh component to its owner and applies both transforms, including the actor's pre-pivot. Instance arrays supply a separate world matrix for each placement. The builder reads the first render LOD, indexed material sections and material overrides, including references to assets inside map packages. It selects diffuse texture parameters and DXT mips with a default maximum dimension of 512. A single oversized mip is resized when needed. A texture is stored once per render pass per level.

The builder decodes the two [lightmap coefficient textures](lighting.md) and matches the directional shadow mask by the active light's GUID. Other light masks are ignored. Where a sky material uses procedural color, a static composite uses the instance's zenith, middle and horizon colors plus its two cloud masks. The published sky meshes reach over 525,000 UE units from the origin in NigerDelta.

MGarden has a separate UE3 Terrain actor. Its 64 child components supply 9 × 9 world-space grids. Together they contain 4,225 distinct positions and form 8,192 triangles. Each child has its own 161 × 161 lightmap region. The 65 × 65 weight texture blends two grass layers and wet soil. The builder applies each layer's stored UV mapping and bakes the blend to one 2048 × 2048 image.

## Water

Run `python3 tools/water.py` after rebuilding the level art. It creates `build/assets/water.bin` from the original material instances, texture packages, reflection captures and WH02 placement reports. The new pass handles 33 sections in Mansion (7), StormVill (3), NigerDelta (5), CastleTown (7), MGarden (1), Waterfall (9) and the First_5min scene (1). Mansion has four pool sections and three cascades, including the one beside the steps. All seven had empty diffuse texture bindings.

The client matches each section by byte offset, vertex count and Adler-32 checksum before removing it from the ordinary draw batch. If the file is missing or the section has changed, the original batch still draws. The water pass uses the level's existing positions, UVs, normals and baked lighting. It animates two layers of normal maps and mixes foam, caustics and reflections from nearby static scene captures. MGarden's referenced sample waterfall texture package is absent, so it uses the dam's stream and normal textures.

With **Effect Detail** on **High** and **Lighting** on **High** or **Medium**, visible pools and waterways also reflect the current scene. The client copies opaque color and depth into a separate framebuffer before drawing water, preserving the viewport aspect ratio within 1280 × 720. The wave normal steers the reflected view ray using the same mirror operation as UE3's `FVector::MirrorByVector` in `UnMath.h`. The screen-space search is specific to this renderer. It tests up to 16 distances and refines the first depth crossing five times.

Foreground silhouettes, hits beneath the water, clear sky and rays leaving the screen fall back to the authored cubemap. Reflections fade at the edges of the view and at long distances. Cascades, lower settings and systems without a suitable HDR framebuffer keep the cubemap path. Characters and particles draw later and do not appear in the reflection. Thin objects can disappear between samples.

`make check-render` checks the section bindings across all seven maps and tests animated, translucent and occluded water on Mansion. A controlled scene checks that a reflected panel changes color, false depth hits retain the cubemap and resized viewports preserve the reflection.

## Limits

The exporter captures initial static poses. It skips hidden components, camera props and clan, observer and sound sublevels. Scripted sequences, skeletal actors, destructible state changes and particles require additional runtime support. The four rendering passes approximate UE3 materials. The standard passes omit dynamic reflections, normal map lighting, moving clouds and other shader effects. Water uses the separate pass above. Of 26,256 sections, 65 use a neutral color because they have no usable diffuse image. These include lens effects, tracers, water and fog volumes, displays and a few ordinary props. A resolved texture can still differ from the full UE3 material.
