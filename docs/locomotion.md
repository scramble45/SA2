# Directional player animation

The in-match sampler uses the supplied SA2 third-person animation sets. Each of 18 [character models](models.md) has an independent skin, bone order and weapon socket. Players sharing a character share a read-only clip bank. Their playback phase, transitions, landing and [hair motion](dynamics.md) advance independently.

## Build and verify

Run from the repository root after [extracting the client](archives.md). The builder needs NumPy, Pillow, the supplied PSKs and the extracted game content. The comparisons also need the existing soldier, rifle, USP45 and Gurkha assets.

```sh
python3 tools/locomotion.py
python3 tests/test_locomotion.py
python3 tests/test_preview_poses.py
g++ -std=c++17 -O2 -Wall -Wextra -Iclient -Iserver tests/locomotion.cpp -o build/test-locomotion
(cd build && ./test-locomotion)
```

The converter accepts the same `--archive`, `--content`, `--out` and repeatable `--family` arguments as `tools/preview_poses.py`. Its default output is about 183 MiB in `build/assets/movement`. The three output files for each family use the same prefix as its gameplay model, such as `soldier`, `red-soldier` or `characters/f_red02/soldier`. Missing movement files select the existing baked animations. The optional hair response uses the existing `preview/<prefix>soldier.dyn` when available.

## Original data

The exporter follows `AT_TP_Male` and `AT_TP_Female` in `Animation/AnimTree/AnimTree_Original/AnimTree_Third_Person.upk` (SHA-256 `e2075c0bfc41955e02efe66481a9bd98f1ae3c2cec314cf756429d379222b414`). It checks the names referenced by these trees against the active `AnimSets` groups in `Anim_PC_Third_Male.upk` and `Anim_PC_Third_Female.upk`. The packages contain other copies of some sequence names. Each family uses 98 tracks, with 1,796 total keys on the male rig and 1,788 on the female rig.

| Sequence family | Count | Female tree exports | Male tree exports |
| --- | ---: | --- | --- |
| Walk, run and crouch movement | 72 | 199, 201–202 | 203, 205–206 |
| Standing and crouching ready with each weapon | 6 | 498–499 posture controls | 505–506 posture controls |
| Jump start, fall, pre-land and land, stationary and four directions | 20 | 215, 454–457 | 216, 458–461 |
| Playback rate tables | | 286–288 | 289–291 |
| Upper-body branch mask | | 5 | 6 |
| Aim offsets | | 188 | 189 |

Each movement set supplies forward, forward-right, right, back-right, backward, back-left, left and forward-left motion. Run, walk and crouch are separate synchronization groups. The original slot mapping selects AR for the M4A1, PT for the USP45 and KN for the Gurkha. The two lighter weapons have their own animation sequences and share a playback rate table. These reference speeds control the pace of animation. Player translation comes from the simulation.

| Weapon | Gait | Forward | Forward diagonal | Side | Back diagonal | Back |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Rifle | Walk | 183.663 | 183.57 | 182.05 | 181.083 | 180.526 |
| Rifle | Run | 303.60 | 300.55 | 248.95 | 214.67 | 197.34 |
| Rifle | Crouch | 75.90 | 75.137 | 62.237 | 53.67 | 49.334 |
| Pistol or knife | Walk | 192.42 | 192.23 | 187.10 | 187.20 | 186.21 |
| Pistol or knife | Run | 337.97 | 337.80 | 332.66 | 332.78 | 331.77 |
| Pistol or knife | Crouch | 150 | 148.50 | 105 | 106 | 97.50 |

## Playback

`Locomotion::sample(pawn, seconds, prefix, bodyVertexCount, world)` evaluates the character once before drawing. The body count excludes the four rifle batches. Pass each body vertex and then each standalone weapon vertex to `position(index, local)` with a continuous index. This keeps the rigid weapon attached to the last matrix, the animated WeaponPoint socket. For a missing pack or dead character, `sample` returns false so the caller can select the prior path.

The sampler rotates horizontal velocity into facing space, shares a stride phase between adjacent directions and advances it from speed, reference rate and original SequenceLength. The last movement key interpolates back to the first within this period. One exception to the usual source timing is male rifle backward walking, export 2056, with 23 keys over 23/30 s. It keeps the recorded period. The `bIsWalking` controls at 23 and 26 specify a 0.25 s transition. The main posture nodes specify 0.10 s. Both fall controls specify 0.23 s of pre-landing time.

Jump blending retains the equipped weapon above the `Point001` or `Spine-Point001` branch and the `Bip_IK_hand_Root` branch. The upper body follows the animated spine pivot. With a world pointer, a downward trace supplies the floor distance during descent. Without it, the sampler estimates a return to the takeoff height. The character-specific vertical aim profiles use each bone's center-up and center-down rotation and translation, retaining parent motion and moving WeaponPoint with its helper.

These are reconstructed playback rules. The network snapshot gives velocity and stance, so the sampler infers walking versus running at the midpoint of the two simulation speeds. It treats speeds up to five units per second as stationary. It interpolates mesh transforms and restores the axes around each pivot. Weapon changes and jumps use a 0.15 s transition. Pitch maps linearly to the vertical profile over ±90°. Full hand IK, the native turn-in-place graph, horizontal aim lag and specialized ladder animation remain outside this sampler. Firing, knife strikes and death use the existing separate action paths.

## File format and checks

* `.pose` is the same little-endian PSE1 layout as the lobby. Its header supplies vertex, matrix and clip counts. Each vertex stores an XYZ bind point, four byte joint indices and four float weights. Each clip stores a 16-byte name, uint32 sample count, float duration and frame-major row-major 3×4 float transforms. The last transform in each frame is the rigid weapon socket.
* `.bones` lists matrix names in order for inspection. The runtime reads the binary files.
* `.motion` starts with MOT1 and uint32 values for the skeletal bone count, spine pivot index and helper index. Next come 72 float speeds ordered by AR/PT/KN, Walk/Run/Sit and the eight directions above. Each bone stores a uint32 parent index, uint32 upper-body flag and float XYZ bind pivot. The final array is weapon × up/down × bone. Each element is an XYZW quaternion and XYZ translation as seven floats.

The source comparison checks four poses per weapon and family, including the moving crouch. All body and weapon coordinates agree with the independent baked geometry within 0.0001 mesh units. The native sampler test exercises 1,296 directional selections, 90 jump trajectories, aim, player isolation, weapon rigidity and fallback. The supplied preview data activate extra hair motion on Leona and Viper.
