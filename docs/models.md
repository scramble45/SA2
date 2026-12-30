# Local character, weapon and motion data

The compatibility client uses two supplied sources. `Sudden Attack 2.zip` holds exported PSK meshes, material descriptions and TGA textures in the nested `SuddenAttack2Assets.zip`. The original game directory extracted from `SuddenAttack2.7z` holds the UE3 animation tracks. The model build uses both. It never starts the original launcher.

## Build and verify

Use Python 3.10 or newer with NumPy and Pillow. Run from the project root after extracting the [game archive](archives.md) to `work/SuddenAttack2`.

```sh
python3 tools/models.py
python3 tests/test_models.py
```

The builder checks for `work/second/SuddenAttack2Assets.zip` first and falls back to the outer ZIP. That fallback uses about 1.1 GB of transient disk space. The generated model and animation files occupy about 180 MB under `build/assets/`. The `--archive`, `--animation` and `--out` options override the two source paths and output directory. On Windows, use a Python interpreter with the same dependencies.

A local check rebuilt all eight outputs using each ZIP source and compared them byte for byte. The generated-model tests check batch widths, normals, walk topology, weapon attachment and first-person sample alignment. A separate software render verified the clothed soldier and sampled idle, recoil and magazine motion. These checks do not establish network or original game compatibility.

## Geometry

The converter reads PSK points, wedges, triangles, materials, skeleton and skin weights. It mirrors PSK Y to obtain +X forward, +Y right and +Z up. Distances use the source model units, approximately centimeters for this character. Each file contains repeated little-endian batches until EOF.

1. Read `uint32 vertex_count, width, height`.
2. Read `width × height × 3` RGB bytes in rows starting at the top left. Let UVs repeat. The magazine has U values above 1.
3. Read `vertex_count` records of eight float32 values in `x y z nx ny nz u v` order. Every three records form a triangle.

| File | Triangles | Batches | Min XYZ | Max XYZ |
| --- | ---: | ---: | --- | --- |
| `rifle.bin` | 10,262 | 4 | −26.98, −2.88, −11.75 | 49.46, 3.34, 12.68 |
| `arms.bin` | 7,404 | 2 | −46.04, −27.91, −22.97 | 23.34, 19.75, 7.32 |
| `soldier.bin` | 26,353 | 9 | −26.83, −27.55, −0.20 | 84.46, 35.30, 178.17 |
| `soldier-left.bin` | 26,353 | 9 | −34.71, −26.71, −0.20 | 84.46, 35.30, 178.17 |
| `soldier-right.bin` | 26,353 | 9 | −34.63, −27.14, −0.20 | 84.46, 35.30, 178.17 |

The rifle consists of the M4A1 upper, barrel, stock and magazine meshes at LOD0 in that order. Its approximate muzzle is `(49.46, 0, 5.66)`. The soldiers include the rifle translated by `(35, 8, 146)`, putting the muzzle at `(84.46, 8, 151.66)`.

All three soldier poses use `PC_TP_Male_Blue01`, the helmet from its `_Hair` mesh and the `_Bag` mesh. The poses are constructed here. Two-link inverse kinematics place wrists on the rifle and feet in staggered or walking positions. Bone indices for the left upper arm, forearm and hand are 8, 12 and 16. The right equivalents are 33, 37 and 41. The left leg starts at 67 and right at 60. Blend poses with matching vertex indices for short strides. The two contact poses approximate motion and can cause foot sliding. The renderer receives diffuse RGB and geometric normals. Opaque batches omit translucent eyelash and lens surfaces.

## First-person animation

`tools/fp_animation.py` reads raw translation and XYZW rotation tracks from `Anim_PC_FP_M4A1.upk` in revision 100701. The parser checks the export names and bone order against the supplied PSK rigs. It evaluates each bone in its parent frame and skins the 89-bone `PC_FP_Male_Blue01` arms into rifle coordinates. The source animation set references the male Red01 preview rig. The Blue01 arm rig has the matching track order. Indices 10 and 46 are the left and right hands.

| Action | UE3 sequence | Rifle and arm exports | Zero-based rows | Duration |
| --- | --- | --- | --- | ---: |
| idle | `FP_Idle_M4A1` | 95, 125 | 0–240 | 8.0000 s |
| fire | `FP_Fire_M4A1` | 92, 117 | 241–251 | 0.3333 s |
| reload | `FP_Reload2_M4A1` | 100, 118 | 252–361 | 3.6333 s |

Both `motion.txt` and `magazine.txt` have 362 space-separated rows in `action seconds x y z pitch yaw roll` order, without headers. Each action restarts at zero and includes the final frame. Angles are degrees. For column vectors, the matrix is `T × Rz(yaw) × Ry(−pitch) × Rx(roll)`. Positive pitch raises the muzzle.

* Apply the motion transform to the rifle and both arms. The first idle sample places the rifle at approximately `(26.778, 7.763, −13.229)` with angles `(0.388, −0.473, −0.023)`. The position accounts for the small offset of Bone001 in the bind pose.
* Apply the corresponding magazine transform to the rifle's fourth batch before the rifle transform. It represents `B_Magazine` relative to the rifle. Interpolate rotations using the shortest arc to avoid angle wrapping.
* `arms.frames` stores 362 frames of 22,212 XYZ float32 triplets, little-endian, headerless, in the batch order of `arms.bin`. The first frame exactly matches the static positions. Each frame takes 266,544 bytes and the file is 96,488,928 bytes. Preserve UVs and update normals from triangles if needed. Use the same interpolated time for all three motion files. To fit a shorter gameplay reload, scale the playback time across the full source duration.

## Source identity

The [outer archive evidence](archives.md) identifies the supplied containers. These nested SHA-256 values were measured locally.

| Input | SHA-256 |
| --- | --- |
| `SuddenAttack2Assets.zip` | `ec0ead555b493cd1581d3d0d5687793dfbed01304c9cea102535ca791b5cfbae` |
| `Anim_PC_FP_M4A1.upk` | `975e685d7df72d75213df253427f8c6cf2a0bf008634b68648bb947fc24e96e6` |
