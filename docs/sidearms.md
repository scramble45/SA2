# USP45 and Gurkha

After building the [base models and characters](models.md), run these commands from the project root.

```sh
python3 tools/sidearms.py
python3 tests/test_sidearms.py
```

The builder reads the local PSKs, materials and UE3 animation packages. It writes about 2.83 GiB to `build/assets/USP45` and `build/assets/Gurkha` for both weapons and all 18 player families. Files are staged in the output directory before publication. Use `--archive` for the original outer ZIP or extracted `SuddenAttack2Assets.zip`, `--content` for the `SA-RE` directory and `--out` to change the output root. Repeat `--weapon` and `--family` to restrict a build. The tests expect the full local set.

## First-person animation

Each weapon folder contains a single [model batch](models.md#geometry) in `weapon.bin`, using the diffuse material from the corresponding LOD0 mesh. The source PSKs under `- weapons and components` are `Pistol_USP45/Pistol_USP45_000_L0.psk` and `Knife_Gurkha/Knife_Gurkha_000_L0.psk`. The pistol has 16,482 vertices after two degenerate faces are removed. The knife has 5,922 vertices.

Each `motion.txt` row has eight fields, `action seconds x y z pitch yaw roll`. Use the column-vector transform `T × Rz(yaw) × Ry(−pitch) × Rx(roll)` with angles in degrees. This transform removes the reference offset and rotation of `Bone001`. Apply it to the hands and weapon together. For the pistol, read the same row of `weapon.frames` to move the slide, magazine and other parts. The Gurkha is rigid.

The parser reads raw `AnimSequence` bone keys from `Animation/Anim_Original/Anim_PC_First_Person`, matching the tracks to each PSK skeleton by name. It checks the 10 weapon and 89 hand tracks on the pistol, and two weapon and 76 hand tracks on the knife. The knife omits 13 terminal hand bones ending in `Nub`. The importer verifies that none of them carry skin weights. It reproduces the M4A1 reference mesh's face filtering and texture grouping to keep the same vertex order.

| Weapon | Output action | Source sequence | Weapon, hand exports | Rows | Source seconds | Stride |
| --- | --- | --- | --- | --- | ---: | ---: |
| USP45 | idle | FP_Idle_USP45 | 41, 54 | 0–32 | 10.66667 | 10 |
| USP45 | fire | FP_Prefire_USP45 | 44, 58 | 33–37 | 0.13333 | 1 |
| USP45 | fire | FP_Postfire_USP45 | 37, 57 | 38–56 | 0.63333 | 1 |
| USP45 | reload | FP_Reload2_USP45 | 46, 60 | 57–94 | 2.46667 | 2 |
| USP45 | reload1 | FP_Reload1_USP45 | 45, 59 | 95–140 | 3.00000 | 2 |
| USP45 | select | FP_Select_USP45 | 47, 61 | 141–174 | 1.16667 | 1 |
| Gurkha | idle | FP_Idle_Gurkha | 30, 51 | 0–70 | 28.00000 | 12 |
| Gurkha | fire | FP_Fire_Gurkha | 29, 52 | 71–110 | 1.30000 | 1 |
| Gurkha | fire2 | FP_Fire2_Gurkha | 34, 53 | 111–141 | 1.00000 | 1 |
| Gurkha | select | FP_Select_Gurkha | 35, 54 | 142–163 | 0.70000 | 1 |

Each action starts at time zero and includes its endpoint. The pistol fire action joins prefire and postfire in 0.76667 seconds and keeps their shared pose once. The idle and reload strides reduce disk usage while preserving sequence duration. The pistol slide starts retracted and returns forward in Reload2. In Reload1 it stays forward, supporting the empty and tactical reload assignments respectively.

The weapon archetypes in `Archetypes/AT_Original/Weapons` give separate playback durations. Export 25 in `SA2Weapon_USP45.upk` specifies 0.108 s prefire, 0.516 s postfire, 2.472 s for each reload and 0.778 s equip. Export 23 in `SA2Weapon_Gurkha.upk` specifies 1.16384 s primary attack, 1.08 s alternate attack and 0.681 s equip. These fields describe animation playback. Fire intervals and hit timing are separate gameplay decisions.

The LOD0 socket in `Weapon/Weapon_Original/Weapon_Asset/Pistol/Pistol_USP45.upk` export 4 places `MuzzleFlashSocket` at approximately (12.63828, 0, 4.75138) relative to `Bone001`. The sibling `Knife/Knife_Gurkha.upk` exports 5–7 place `EndControl`, `MidControl` and `StartControl` at (4.5, 0, 34.25), (−1, 0, 19.25) and (−1, 0, 0).

## Character streams

All `.frames` files contain headerless little-endian float32 XYZ triplets in batch order. Preserve the original UVs and textures. The paths in the last two columns are relative to the selected weapon folder.

| Player | Base models under build/assets | Hand motion | Body motion |
| --- | --- | --- | --- |
| m_blue01 | arms.bin, soldier.bin | arms.frames | soldier.frames |
| m_red01 | red-arms.bin, red-soldier.bin | red-arms.frames | red-soldier.frames |
| Other families | characters/KEY/arms.bin, characters/KEY/soldier.bin | characters/KEY/arms.frames | characters/KEY/soldier.frames |

Hand frames match all vertices of the corresponding arm model. Both the hands and any moving weapon vertices use the row index from `motion.txt`. This gives 175 samples for the pistol and 164 for the knife.

Body streams use 52 rows each. Construct the geometry by removing the last four rifle batches from the player's existing soldier model and appending the single batch from the new `weapon.bin`. Each pose places the weapon rigidly on the player's `WeaponPoint` socket on `W_Helper`. The [character importer](models.md#character-selection) supplies the shared socket for female variants 04 and 05. Use only the body portion of the existing death animation when the dropped weapon is hidden.

| Rows | Sequence | Male pistol | Female pistol | Male knife | Female knife |
| --- | --- | ---: | ---: | ---: | ---: |
| 0 | W_Ready_PT or KN | 2409 | 2098 | 2314 | 2006 |
| 1–20 | M_PT_Walk_F or M_KN_Walk_F | 2446 | 2144 | 2337 | 2033 |
| 21 | W_Sit_Ready_PT or KN | 2410 | 2099 | 2315 | 2005 |
| 22–51 | M_PT_Sit_F or M_KN_Sit_F | 2438 | 2136 | 2328 | 2025 |

The last four columns are local exports from `Anim_PC_Third_Male.upk` and `Anim_PC_Third_Female.upk`. The converter keeps the first sample of each ready sequence and all samples of each movement sequence. Loop rows 1–20 or 22–51 independently.

## Verification and limits

The tests check action times, frame widths, finite coordinates, idle loop continuity, slide and magazine travel, stance heights, stride changes and rigid weapon placement across all 18 families. Sampled software renders showed the pistol and knife in the hands of both male and female bodies and verified first-person idle, recoil, reload and attack poses. These checks cover the local conversion. They do not measure in-game camera offsets, transitions, arm clipping or timing in a running original client. Third-person firing, reloading, slashes, additional movement directions and first-person death and gesture tracks remain outside this export.

| Source | SHA-256 |
| --- | --- |
| Anim_PC_FP_Pistol/Anim_PC_FP_USP45.upk | `f220fa509250d1878ca25be209c5ee791b978e44b9a2116b76be97819a2e6eed` |
| Anim_PC_FP_Knife/Anim_PC_FP_Gurkha.upk | `b2ae358b0dfc4f21fcc09ebfdedd02ebbf0590974b57a8f41558ab5c334e86ab` |

## Compact pistol rigs

Run `python3 tools/pistols.py` after extracting the original assets. The output in `build/assets/pistols` uses the shared sleeve rigs built by `tools/ak47.py`. It includes the held mesh, first-person mesh, poses, five radio gestures and seven sound effects per pistol. The Desert Eagle uses the production animation set. The parallel TEST set is excluded. Anaconda reload props are hidden in the held mesh.

| Weapon | Source mesh | Archetype export | Samples | Joints | Partial / empty transfer (seconds) |
| --- | --- | ---: | ---: | ---: | ---: |
| Desert Eagle | Deagle | 63 | 436 | 12 | 1.624209 / 1.692480 |
| Anaconda | Anaconda | 25 | 356 | 17 | 1.806626 / 1.806626 |
| B93R | M93R | 26 | 446 | 10 | 1.810995 / 1.448354 |

Transfer times use the reload notification scaled to the multiplayer duration. The Anaconda shares its reload animation across both states. Run `python3 tests/test_pistols.py` for source comparisons and `make check-render` for Warehouse captures. The client uses these rigs in first person and the held meshes on the shared third-person pistol socket. Third-person recoil follows the original standing and crouching pistol attachment tracks overlaid on the current movement pose. The particle systems use the existing pistol effects at the individual muzzle and shell sockets. The Anaconda has no shell ejection during firing.
