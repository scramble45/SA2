# Local character, weapon and motion data

The compatibility client uses two supplied sources. `Sudden Attack 2.zip` holds exported PSK meshes, material descriptions and TGA textures in the nested `SuddenAttack2Assets.zip`. The original game directory extracted from `SuddenAttack2.7z` holds the UE3 animation tracks. The model build uses both. It never starts the original launcher.

## Build and verify

Use Python 3.10 or newer with NumPy and Pillow. Run from the project root after extracting the [game archive](archives.md) to `work/SuddenAttack2`.

```sh
python3 tools/models.py
python3 tests/test_models.py
```

The builder checks for `work/second/SuddenAttack2Assets.zip` first and falls back to the outer ZIP. That fallback uses about 1.1 GB of transient disk space. The generated model and animation files occupy about 444 MB under `build/assets/`. Use `--archive` for an alternative ZIP, `--content` to point at another extracted `SA-RE` directory, `--animation` for an M4A1 first-person package override and `--out` for the output directory. On Windows, use a Python interpreter with the same dependencies.

A local check rebuilt all 15 outputs using each ZIP source and compared them byte for byte. The generated-model tests check batch widths, normals, walk topology, weapon attachment and first-person sample alignment. A separate software render verified both teams’ soldiers and sampled walking, crouching, falling, idle, recoil and magazine motion. These checks do not establish network or original game compatibility.

## Geometry

The converter reads PSK points, wedges, triangles, materials, skeleton and skin weights. It mirrors PSK Y to obtain +X forward, +Y right and +Z up. Distances use the source model units, approximately centimeters for this character. Each file contains repeated little-endian batches until EOF.

1. Read `uint32 vertex_count, width, height`.
2. Read `width × height × 3` RGB bytes in rows starting at the top left. Let UVs repeat. The magazine has U values above 1.
3. Read `vertex_count` records of eight float32 values in `x y z nx ny nz u v` order. Every three records form a triangle.

| File | Triangles | Batches | Min XYZ | Max XYZ |
| --- | ---: | ---: | --- | --- |
| `rifle.bin` | 10,262 | 4 | −26.98, −2.88, −11.75 | 49.46, 3.34, 12.68 |
| `arms.bin` | 7,404 | 2 | −46.04, −27.91, −22.97 | 23.34, 19.75, 7.32 |
| `red-arms.bin` | 6,898 | 2 | −44.37, −26.99, −22.93 | 23.31, 19.56, 7.37 |
| `soldier.bin` | 26,353 | 9 | −24.60, −23.52, 0.73 | 89.52, 34.22, 171.14 |
| `red-soldier.bin` | 26,328 | 11 | −25.71, −22.15, 1.16 | 89.52, 33.65, 171.15 |

## Third-person poses

The unprefixed model uses `PC_TP_Male_Blue01` and the `red-` files use `PC_TP_Male_Red01`. Each includes its own `_Hair` and `_Bag` geometry. The converter maps all 81 animation tracks to matching bone names because each skeleton stores a different order. The base model contains geometric normals and diffuse RGB. Separately modeled Blue01 eyelashes and lens surfaces remain omitted.

After building all 18 models with `tools/models.py` and `tools/characters.py`, run `python3 tools/character_materials.py`. It compares the diffuse RGB bytes to the original textures before exporting one `soldier-materials.bin` file per family. These files restore the alpha channel for hair, lashes and accessories and include tangent-space normal maps and specular intensity for eyes and skin. Old data without those files falls back to opaque geometry.

The renderer rebuilds smooth normals after posing a preview. It preserves hard edges by grouping corners with matching rest positions and normals. The skin shader approximates the original lighting. Run `make check-render` to verify all 18 material sets and render close-ups under `build/captures/face-*.ppm`.

The pose data come from raw tracks in `Anim_PC_Third_Male.upk`. `Anim_PC_TP_AR` (export 3064) supplies standing, walking and crouching. `Anim_PC_TP_Death` (export 3069) supplies one fall. The builder uses the source track order for time, matches the animation tracks to each mesh by name and evaluates parent transforms before skinning each vertex. The rotating root in the fall uses the opposite quaternion convention from the child tracks. This interpretation was checked against the resulting foot, head and torso positions.

Each headerless `.frames` stream contains little-endian float32 XYZ triplets in the corresponding `.bin` vertex order, including all four rifle batches. Blue uses 79,059 vertices or 948,708 bytes per frame. Red uses 78,984 vertices or 947,808 bytes. Prepend `red-` to the filenames below for Red01. Frame indices start at zero.

| Output | Source sequence | Export | Output rows | Sampling |
| --- | --- | ---: | --- | --- |
| `soldier.bin` | `W_Ready_AR` | 2036 | static | First frame |
| `soldier.frames` | `M_AR_Walk_F` | 2057 | 0–19 | 30 Hz, 0.6333 s from first to last |
| `soldier-crouch.frames` | `W_Sit_Ready_AR` | 2037 | 0 | First frame |
| `soldier-crouch.frames` | `M_AR_Sit_F` | 2002 | 1–30 | 30 Hz, 0.9667 s from first to last |
| `soldier-death.frames` | `D_Head_B` | 2194 | 0–9 | Every fifth source frame, 1.50 s total |

The widest forward strides occur at frames 5 and 15. Loop the walk and crouch movement samples without including the static pose. The fall includes the original forward displacement. Hide the rifle during the fall if the character releases it. These exports preserve source poses before runtime animation blending, aim offsets, collision response or actor scaling. They do not establish which clips the original game selected in a given match.

The rifle consists of the M4A1 upper, barrel, stock and magazine meshes at LOD0 in that order. They occupy the last four batches of each soldier model. When blending poses, include these batches so the rifle follows the hands. Both third-person character UPKs specify the `WeaponPoint` socket on `W_Helper`, with relative location `(0, 0.8279117, 0)` and rotation `(−1200, 0, 0)` in UE3 rotator units. The converter applies this socket to the animated bone. An estimated barrel tip at `(49.46, 0, 5.66)` in rifle space maps to approximately `(89.45, 13.40, 142.44)` in the ready pose and `(99.90, 14.46, 138.73)` at both walk samples. All coordinates are local to the unscaled model.

## First-person animation

`tools/fp_animation.py` reads raw translation and XYZW rotation tracks from `Anim_PC_FP_M4A1.upk` in revision 100701. The parser checks export and bone names against the supplied PSK rigs. It evaluates each bone in its parent frame and skins both 89-bone rigs, `PC_FP_Male_Blue01` and `PC_FP_Male_Red01`, into rifle coordinates. The source animation set references the Red01 preview rig. The builder verifies that both teams have identical weapon and magazine transforms. Indices 10 and 46 are the left and right hands.

| Action | UE3 sequence | Rifle and arm exports | Zero-based rows | Duration |
| --- | --- | --- | --- | ---: |
| idle | `FP_Idle_M4A1` | 95, 125 | 0–240 | 8.0000 s |
| fire | `FP_Fire_M4A1` | 92, 117 | 241–251 | 0.3333 s |
| reload | `FP_Reload2_M4A1` | 100, 118 | 252–361 | 3.6333 s |
| reload1 | `FP_Reload1_M4A1` | 99, 130 | 362–471 | 3.6333 s |
| select | `FP_Select_M4A1` | 101, 119 | 472–505 | 1.1667 s |

Both `motion.txt` and `magazine.txt` have 506 space-separated rows in `action seconds x y z pitch yaw roll` order, without headers. Each action restarts at zero and includes the final frame. Angles are degrees. For column vectors, the matrix is `T × Rz(yaw) × Ry(−pitch) × Rx(roll)`. Positive pitch raises the muzzle.

* Apply the motion transform to the rifle and both arms. The first idle sample places the rifle at approximately `(26.778, 7.763, −13.229)` with angles `(0.388, −0.473, −0.023)`. The position accounts for the small offset of Bone001 in the bind pose.
* Apply the corresponding magazine transform to the rifle's fourth batch before the rifle transform. It represents `B_Magazine` relative to the rifle. Interpolate rotations using the shortest arc to avoid angle wrapping.
* Read each headerless frame as little-endian XYZ float32 triplets in the same batch order as its team's arm model. The first frame exactly matches the static positions. Preserve UVs and update normals from triangles if needed. Use the same interpolated time for the rifle, magazine and hands. To fit a shorter gameplay reload, scale playback time across the full source duration.

| Stream | Model | Frames | Vertices per frame | Bytes per frame | Total bytes |
| --- | --- | ---: | ---: | ---: | ---: |
| `arms.frames` | `arms.bin` | 506 | 22,212 | 266,544 | 134,871,264 |
| `red-arms.frames` | `red-arms.bin` | 506 | 20,694 | 248,328 | 125,653,968 |

## Source identity

The [outer archive evidence](archives.md) identifies the supplied containers. These nested SHA-256 values were measured locally.

| Input | SHA-256 |
| --- | --- |
| `SuddenAttack2Assets.zip` | `ec0ead555b493cd1581d3d0d5687793dfbed01304c9cea102535ca791b5cfbae` |
| `Anim_PC_FP_M4A1.upk` | `975e685d7df72d75213df253427f8c6cf2a0bf008634b68648bb947fc24e96e6` |
| `Anim_PC_Third_Male.upk` | `82341eaab6baf3fef13cd6da0b0c5c6e780db7d094fc6aa9154c0223a7020a62` |
| `PC_TP_Male_Blue01.upk` | `be6341e026aa0c09eea82f05e88dbe47b34d4d0308874761555e8d45f9978c88` |
| `PC_TP_Male_Red01.upk` | `c7b86d50032cfc6e2d433daf8ef6174ded79e4ea98e930f9e3c719bc0791c3c6` |

## Character selection

Run `python3 tools/characters.py` following the default model build. It writes per-character body, hands and frame data for all 16 additional [menu families](menu.md). The renderer selects a body for the server-assigned family and loads that player's first-person hands. Female character movement uses the original female animation exports 1745, 1737, 1746, 1728 and 1853. The two female families with numbers 04 and 05 have PSK models but lack corresponding gameplay packages. The importer uses their W_Helper attachment after verifying the same relative transform in the other eight female packages. The lobby displays a rotatable version of the gameplay model with its ready pose. Original lobby-specific models, animation blending and secondary hair physics remain outstanding.
