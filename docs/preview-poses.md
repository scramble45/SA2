# Lobby and inventory animation

Run the [character and model builders](models.md) and [sidearm builder](sidearms.md) first for the meshes used at runtime. Generate and verify the local previews with these commands.

```sh
python3 tools/preview_poses.py
python3 tests/test_preview_poses.py
```

The exporter reads the supplied SA2 packages and PSK archive. It writes about 155 MiB under `build/assets/preview` for all 18 bodies, nine clips per body and the cinematic AK47. Options include `--archive` for either ZIP, `--content` for the SA-RE directory, `--out` for the preview folder and repeatable `--family` for individual characters. Each build replaces only the requested pose and bone files and the shared cinematic rifle. The tests expect all 18 families.

## What the game requests

The script source in `SA2Game.u` provides three useful checks.

* `SA2LobbyPlayerController.SpawnPreviewPawn` loads the current character, looks up the equipped primary and plays its lobby idle if the equipment lookup succeeds.
* `SA2LobbyPawn.PlayLobbySelectAnimation` plays the full-body select sequence at rate 1, blending in for 0.25 seconds if a previous custom sequence is active. Its timer starts the looping idle at the end of select.
* `SA2LobbyPawn.PlayLobbyIdleAnimation` looks up the animation by the weapon's `LobbyIdleAnimation` property. The USP45 archetype uses the Deagle sequence names.

The three archetypes under `Archetypes/AT_Original/Weapons` are `SA2Weapon_M4A1.upk` export 127, `SA2Weapon_USP45.upk` export 25 and `SA2Weapon_Gurkha.upk` export 23. Their select and idle references resolve to the following original sequences in `Animation/Anim_Original/Anim_PC_Third_Person/Anim_Lobby/Anim_Facial_TP_{Male,Female}.upk`. All export pairs are male then female. Durations are in seconds.

| Clip | Sequence | Exports | Output samples | Duration |
| --- | --- | --- | --- | --- |
| rifleSelect | Lobby_AR_M4A1_Select | 84 / 92 | 46 / 45 | 1.500 / 1.533 |
| rifle | Lobby_AR_M4A1_Idle | 83 / 91 | 372 / 364 | 37.033 / 36.267 |
| pistolSelect | Lobby_PT_Deagle_Select | 92 / 100 | 46 / 45 | 1.500 / 1.533 |
| pistol | Lobby_PT_Deagle_Idle | 91 / 99 | 372 / 359 | 37.067 / 37.067 |
| knifeSelect | Lobby_KN_Select | 78 / 88 | 43 / 51 | 1.400 / 1.667 |
| knife | Lobby_KN_Idle | 80 / 87 | 317 / 68 | 31.533 / 2.333 |
| idle | Lobby_KN_Idle, relaxed excerpt | 80 / 87 | 77 / 68 | 2.533 / 2.333 |
| intro | Lobby_IntroAnim_A | 103 / 114 | 241 / 241 | 8.000 / 8.000 |
| kneel | Lobby_IntroAnim_A, frames 185–240 | 103 / 114 | 56 / 56 | 1.833 / 1.833 |

**Unarmed preview is an approximation.** I found no dedicated unarmed inventory clip in these lobby packages. The default facial base sequences hold the hands up in a reference pose. The `idle` clip keeps the relaxed arms-down portion of `Lobby_KN_Idle`, male frames 870–946 and female 0–67. Hide the weapon for this clip. The hand shapes still reflect the original poses.

The exporter matches all raw track names against the supplied Blue01 lobby skeleton of the same sex, then selects each gameplay body's own indices by bone name. The gameplay meshes have 81 male or 117 female bones. The 38 additional facial tracks in each lobby skeleton have no counterparts in these gameplay meshes. The preview reuses existing face geometry and materials, so it omits those facial deformations. Hair and bags retain their PSK weights and the exporter adjusts small accessory reference-pose offsets to align with the body's rest points. The long idle gestures are sampled at about 10 Hz, preserving endpoints and duration. All select and cinematic samples are kept.

## Cinematic

In `Umap/Lobby/Final_Lobby_P.umap`, tracks 156 and 158 play `Lobby_IntroAnim_A` on the full body. Actor 423 is at (−2431.996, −761.291, 1159.998), yaw 16384 Unreal rotation units or +90°, with scale 0.7. The complete `intro` retains its authored root travel in actor space. The stationary `kneel` excerpt applies a fixed shift using the frame 200 pelvis XY and an estimated floor at Z = −150, then removes the weapon's frame 200 yaw. The character aims approximately down +X at excerpt frame 15. Preserve motion and recoil by applying a single placement to the whole clip.

Actor 422 and component 434 identify the original weapon as `Lobby_AnimWeapon_00.Lobby_Anim_AR_AK47_002`. The actor attaches to `W_Helper` with the map's small relative translation and rotation. The cinematic clips include this offset in their last matrix. Inventory clips use `WeaponPoint`, which includes an extra −1200 rotation units of pitch on male meshes.

The shared `ak47.bin` contains the actual render buffers of `Weapon/Weapon_Original/Lobby_AnimWeapon/Lobby_AnimWeapon_00.upk` export 5. Its 10,821 triangles are grouped by upper, barrel, stock and magazine. The four `AR_AK47_*_002_D` diffuse texture references match TGAs in the supplied archive. Export 6 places `Muzzle` on `Silence_socket` with local offset (3, 0, 0). Transform (51.602436, 0, 3.495456) by the clip's last matrix for the muzzle effect. The inventory M4A1 uses the existing `rifle.bin`.

The event times below are Matinee timeline seconds. Apply any slow motion to the timeline before sampling positions and testing the cues. Tracks 212 and 213 include a reduction to 0.01 playback speed near 6.9 seconds. The pose files keep original sequence time. The final excerpt begins 6.166667 seconds into the timeline.

| Muzzle tracks | First burst | Second burst | Single | Second burst in kneel | Single in kneel |
| --- | --- | --- | --- | --- | --- |
| Male 225, 226 | 5.6443–5.9343 | 6.3644–6.7144 | 6.9510 | 0.198–0.548 | 0.784 |
| Female 214, 215 | 5.5061–5.7961 | 6.4368–6.7868 | 7.0233 | 0.270–0.620 | 0.857 |

## File layout

Paths relative to `build/assets/preview` are `soldier.pose` for m_blue01, `red-soldier.pose` for m_red01 and `characters/KEY/soldier.pose` for all other families. The sibling `.bones` file lists names by zero-based matrix index, one per line. `WeaponPoint` labels the final rigid transform in every clip.

All values in the pose file are little-endian. No alignment padding is used.

| Section | Layout | Meaning |
| --- | --- | --- |
| Header | `<4sIII` | PSE1, number of body vertices, number of matrices, number of clips |
| Body | `<3f4B4f` per vertex | PSK rest XYZ, four uint8 bone indices, four normalized weights |
| Clip header | `<16sIf` | Zero-padded ASCII name, sample count, duration in seconds |
| Clip data | `float32[samples][matrices][3][4]` | Row-major affine transforms acting on column vectors |

Each clip header is immediately followed by its data. Find clips by name. Body records use the corresponding `soldier.bin` order excluding its last four rifle batches. The matrices already include the PSK axis conversion for the body. To skin a point, transform its rest XYZ with each indexed matrix and sum using the four weights. For the weapon, multiply its existing model-space vertices directly by the final matrix, once. Apply the same world placement to body and weapon. To interpolate, calculate `time / duration * (sampleCount - 1)` and use `PoseBank::interpolate` on adjacent transforms. Lobby clips blend translations linearly and rotations along the shorter quaternion arc. Use a loop for idle poses, and play select once before switching to its corresponding idle.

## Checks

The tests exercise the binary format, body vertex counts, weight sums, clip timings, matrix handedness, loop endpoints, standing and kneeling heights, rifle geometry and consistency between the complete intro and its recentered excerpt. Local software renders checked sample male and female bodies and grip placement. Source inspection and these renders do not establish full camera, lighting or facial parity with the running original client.

| Package | SHA-256 |
| --- | --- |
| Anim_Facial_TP_Male.upk | `cd9c63039778bbaa715e058368f8d5a8afaff4a45142f8063f11ac97293ed0ff` |
| Anim_Facial_TP_Female.upk | `4ecf73eaef7c118c2a1d70b9155d923a8c0cbba2993439f77cd9d6fa977f2647` |
| Final_Lobby_P.umap | `eb7fbc1d2e38b1d1becb54893687cf630454d18d503721a08b9b42103973f57d` |
| Lobby_AnimWeapon_00.upk | `532d2d57d78ab25b24b8d86e1c0136ce7f8ea0b8ce9d86f6fcec28e22882c373` |
