# Hit effects from the supplied client

Run from the project root with a [local game directory](archives.md) available. Python, Pillow and NumPy are required.

```sh
python3 tools/blood.py
python3 tests/test_blood.py
python3 tools/scripts.py --class SA2Pawn --lines 1326:1419
python3 tools/scripts.py --class SA2Pawn --lines 4689:4789
python3 tools/scripts.py --class SA2GFxHUD_HitDirection --lines 16:129
```

The converter writes 18 textures and `source.json` under `build/assets/blood/`. Use `--game` and `--output` to select other directories. Each image begins with two little-endian 32-bit dimensions, then straight RGBA8 in row order from the top. The JSON records material paths and timing curves, template bindings, active particle distributions and 71 frames of HUD scale and alpha.

## Directional feedback

`SA2PlayerController.ClientPlayTakeHit` lines 1548–1584 calls the normal HUD indicator. Only scenario play also calls the full-screen boundary manager.

* `direction.rgba` is the 255 × 112 bitmap from `SA2HUD.upk` movie export 58, the same image as `damage.rgba`. Sprite 7 plays at 30 Hz. Its first five scale values are approximately 1.134, 1.0754, 1.0335, 1.0084 and 1. It holds full opacity through frame 12, reaches half on frame 41 and disappears on frame 70. At rest, Direction0 is centered 11.75 units right and 279 above the pivot. Each tick the script rotates this root toward the attacker's last position. Direction4 for falls is fixed, with the same bitmap rotated 180 degrees and centered 6.75 right and 311 below. The low-gore root tints the image white at 179/256 opacity.
* `hud-up`, `hud-right`, `hud-down` and `hud-left` use the 1024² textures in `Level_FX_02.upk` exports 8071, 8070, 8068 and 8069. The time-varying materials 4534–4537 animate opacity through 1, 0.7 and 0 at 0, 0.35 and 0.7 seconds. The material squares the product of texture alpha and opacity and samples the scene. The exported texture preserves the source RGB and alpha. The separate ten-second slot timer does not set visible duration. Slots 0–3 map the whole image to the viewport. Slots 4 and 6 reverse U and slots 5 and 7 reverse V. See `SA2BoundaryBloodEffectManager` lines 15–135.

## Decals

The default object at `SA2Game.u` export 13601 supplies four wall materials, a floor material and one body material. `BloodInfo.upk` export 1 inherits these. Export 2 clears the decal references for the low-gore path. The script traces from the hit bone along the shot direction for a live pawn and downward for a dying pawn. It chooses the floor variant when the hit normal's Z meets WalkableFloorZ. World width and height are 100 times a random scale between 1 and 1.5 with projection depth 20. A body mark is attached to the hit bone at 64 × 64 × 10 with random rotation.

| Output | Env_FX_01 material | Texture | Material cycle |
| --- | ---: | ---: | ---: |
| wall0 | 2738 | 2781 | 5 s |
| wall1 and floor | 2739 | 2783 | 5 s |
| wall2 | 2737 | 2784 | 5 s |
| wall3 | 2740 | 2785 | 5 s |
| body | 2736 | 2778 | 10 s |

The material holds opacity until 70% of its cycle, then fades to zero. Size-Ani scales centered UVs from 5 to 1 over the first 0.15 s on walls or 0.1 s on the body. Wall2 instead adds 0.1 times Alpha-Ani to V when sampling the clamped `reveal` mask, export 2851. Alpha-Ani runs from 1 to 10 in 0.15 seconds. The original modulate shader adds 0.025 to the linear texture color, or 0.06 for wall2. The converter represents this as straight RGBA with the same appearance over white. Actual modulation on colored surfaces can differ. WallBloodDistance, WallBloodLifeTime and BodyBloodLifeTime are config fields whose runtime values are unavailable. The cycle lengths come directly from the material curves.

## Impact particles

In the normal third-person path a living pawn emits at the hit location along the negated, normalized shot momentum plus half a random unit vector. The effect attaches to the hit bone. The lethal hit path uses a relative location on the mesh. `BloodInfoAdult` maps upper body, limbs and head to two particle systems in `Weapon_FX_01.upk`. The table uses their first LOD. The converter checks each module's enabled flag.

| System | Emitter | Output | Initial count | Lifetime |
| --- | ---: | --- | ---: | --- |
| Body 21510 | 21103 | spray | 4 | 0.2 s |
| Body | 21100 | dot | 4 | 1–2 s |
| Body | 21101 | hit | 1 | 0.4 s |
| Body | 21104 | streak | 6 | 1.5 s |
| Body | 21102 | spot | 1 | 0.2 s |
| Head 21511 | 21105 | head | 10, plus 50/s over 0.2 s | 2.4–2.5 s |
| Head | 21106 | hit material, alternate tint | 5 | 1 s |

The plane mesh override uses `M_BloodSpray_Mesh_02` and texture 2772 in `Env_FX_01.upk`. Choose one random cell of the 512² spray atlas at spawn, with UV origin (column/2, row/2) and size (0.5, 0.5). The other outputs use full UVs. Material 7 combines the color texture 2801, tiled noise 2805 and smoke 2864 with a mask cutoff of 0.4. Material 8 combines 2801 with smoke 2868 and dust 2791. Material 14 samples the color texture and three flares at 2824, 2826 and 2827. These sprites approximate moving UVs, vertex tint and peak opacity with a fixed bake. The exported distributions retain source values, including the reversed Min and Max on the body dot lifetime. The original runtime's LOD selection, animated shader inputs, scene reflections, separate low-gore particles and native effect gates are outside this conversion.
