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

The converter accepts the same `--archive`, `--content`, `--out` and repeatable `--family` arguments as `tools/preview_poses.py`. Its default output is about 277 MiB in `build/assets/movement`. The five output files for each family use the same prefix as its gameplay model, such as `soldier`, `red-soldier` or `characters/f_red02/soldier`. Missing movement files select the existing baked animations. Older movement packs without the 26 MiB action layer still play all 98 base clips. The optional hair response uses the existing `preview/<prefix>soldier.dyn` when available.

## Original data

The exporter follows `AT_TP_Male` and `AT_TP_Female` in `Animation/AnimTree/AnimTree_Original/AnimTree_Third_Person.upk` (SHA-256 `e2075c0bfc41955e02efe66481a9bd98f1ae3c2cec314cf756429d379222b414`). It checks the names referenced by these trees against the active `AnimSets` groups in `Anim_PC_Third_Male.upk` and `Anim_PC_Third_Female.upk`. The packages contain other copies of some sequence names. Each family uses 176 tracks, with 3,450 total keys on the male rig and 3,473 on the female rig.

| Sequence family | Count | Female tree exports | Male tree exports |
| --- | ---: | --- | --- |
| Walk, run and crouch movement | 144 | 199, 201–202 | 203, 205–206 |
| Standing and crouching ready with each weapon | 12 | 498–499 posture controls | 505–506 posture controls |
| Jump start, fall, pre-land and land, stationary and four directions | 20 | 215, 454–457 | 216, 458–461 |
| Playback rate tables | | 286–288 | 289–291 |
| Upper-body branch mask | | 5 | 6 |
| Aim offsets | | 188 | 189 |

Each movement set supplies forward, forward-right, right, back-right, backward, back-left, left and forward-left motion. Run, walk and crouch are separate synchronization groups. The original slot mapping selects AR for assault rifles, PT for pistols, KN for the Gurkha, GN for the G400, SMG for the MP5 and SR for the TRG21. The three lighter weapons have their own animation sequences and share a playback rate table. These reference speeds control the pace of animation. Player translation comes from the simulation.

| Weapon | Gait | Forward | Forward diagonal | Side | Back diagonal | Back |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Assault rifle, SMG or sniper rifle | Walk | 183.663 | 183.57 | 182.05 | 181.083 | 180.526 |
| Assault rifle, SMG or sniper rifle | Run | 303.60 | 300.55 | 248.95 | 214.67 | 197.34 |
| Assault rifle, SMG or sniper rifle | Crouch | 75.90 | 75.137 | 62.237 | 53.67 | 49.334 |
| Pistol, knife or grenade | Walk | 192.42 | 192.23 | 187.10 | 187.20 | 186.21 |
| Pistol, knife or grenade | Run | 337.97 | 337.80 | 332.66 | 332.78 | 331.77 |
| Pistol, knife or grenade | Crouch | 150 | 148.50 | 105 | 106 | 97.50 |

## Playback

`Locomotion::sample(pawn, seconds, prefix, bodyVertexCount, world, stage, elapsed)` evaluates the character once before drawing. The body count excludes the four rifle batches. Pass each body vertex and then each standalone weapon vertex to `position(index, local)` with a continuous index. This keeps the rigid weapon attached to the last matrix, the animated WeaponPoint socket. For a missing pack or dead character, `sample` returns false so the caller can select the prior path.

The sampler rotates horizontal velocity into facing space, shares a stride phase between adjacent directions and advances it from speed, reference rate and original SequenceLength. The last movement key interpolates back to the first within this period. The male AR, SMG and SR backward walks retain the recorded 23 keys over 23/30 s. The `bIsWalking` controls at 23 and 26 specify a 0.25 s transition. The main posture nodes specify 0.10 s. Both fall controls specify 0.23 s of pre-landing time.

Jump blending retains the equipped weapon above the `Point001` or `Spine-Point001` branch and the `Bip_IK_hand_Root` branch. The upper body follows the animated spine pivot. With a world pointer, a downward trace supplies the floor distance during descent. Without it, the sampler estimates a return to the takeoff height. The character-specific vertical aim profiles use each bone's center-up and center-down rotation and translation, retaining parent motion and moving WeaponPoint with its helper.

The renderer and server hit geometry sample adjacent keys and crossfade movement using normalized shortest-arc quaternion interpolation. This follows the sign convention of UE3 build 10897 in `UnMath.h` (`LerpQuat`). Each relative rotation is computed between two mesh-space transforms with the same handedness. The sampler interpolates the transformed bind pivot separately so a bent limb rotates around its joint. The weapon socket uses its origin. The baked clips still differ from UE3's full parent-local animation graph.

These are reconstructed playback rules. The network snapshot gives velocity and stance, so the sampler infers walking versus running at the midpoint of the two simulation speeds. It treats speeds up to five units per second as stationary. It interpolates mesh transforms and restores the axes around each pivot. Weapon changes and jumps use a 0.15 s transition. Pitch maps linearly to the vertical profile over ±90°. Full hand IK, the native turn-in-place graph, horizontal aim lag and specialized ladder animation remain outside this sampler. Firing, knife strikes and death use the existing separate action paths.

## Drawing and reloading

The supplied M4A1, USP45 and Gurkha packages import `WAProp_Rifle_M4A1`, `WAProp_Pistol` and `WAProp_Melee_Gurkha`. Their exports in `WeaponAttachmentProperties.upk` are 210, 78 and 204. The converter follows each `AnimationInfos` entry to its stance-specific sequence, including inherited properties. The following clip numbers are exports in the corresponding third-person animation packages, with standing first and crouching second.

| Action | Attachment data export | Male clips | Female clips | Original time |
| --- | ---: | --- | --- | --- |
| Draw M4A1 | 101 | 2024, 2012 | 1711, 1719 | 1 s, except 1.267 s for the crouching female |
| Draw USP45 | 72 | 2424, 2428 | 2117, 2126 | 1 s |
| Draw Gurkha | 26 | 2295, 2299 | 2022, 2002 | 0.833 s |
| Reload M4A1 | 130 | 2063, 2064 | 1761, 1762 | 3.333 s |
| Reload USP45 | 71 | 2423, 2427 | 2116, 2125 | 2.167 s |
| Reload AK47 | 111 | 2059, 2060 | 1757, 1758 | 3 s male, 3.033 s female |
| Reload Magnum | 80 | 2454, 2453 | 2151, 2152 | 2.167 s |

The AK47 and Magnum select reload overrides through WAProp_Rifle_AK47 (208) and WAProp_Pistol_Anaconda (206). The M16 imports the M4A1 attachment. Older banks with ten entries retain the rifle and pistol defaults.

All fourteen tracks are additive. The builder checks every local key against the referenced base and target poses. It expresses the rotation axis and translation in the parent bind frame so the client can apply them to the moving skeleton before vertical aim. Each crouched track originally used its weapon's crouching movement ready pose as its base. The runtime applies the deltas to the current stance. The magazine remains part of the rigid third-person gun, so the hand motion does not independently detach it.

`SA2Weapon` lines 3651–3659, 3882 and 4045 start these actions without forcing a playback duration. `SA2Pawn` lines 3711–3716, 3784–3801 and 3821–3865 select the rate-based action slot and let the sequence finish after a return to the neutral action. The sampler infers the start from the replicated draw or reload timer, runs at the original rate of 1 and blends in over 0.15 s. It fades out over the 0.25 s default from `SA2Game.u` export 35628. A subsequent weapon change or shot can interrupt playback. The third-person action is independent of the ammunition transfer and first-person timer.

## First-person sway

SA2Pawn lines 1478–1502, 1774–1913 and 1995–2017 combine a shared vertical dip with a separate right/up displacement of the held item. SA2CameraOffsetMgr lines 134–151 shape the first half of acceleration and the last half of decay with a cosine curve. Both take 100 ms. Changes of direction in the envelope start from the current amplitude. Local footsteps use the same phase, which advances at 1.5 Hz running and 1 Hz walking.

The base SA2Weapon defaults are overridden by all nine equipped items. Their horizontal and vertical amplitudes are 0.078 and 0.03, with a maximum pawn amplitude of 10. The first-person projection already follows the eye, so it receives only the extra displacement. The camera dip is 60% of WalkBob.Z and peaks at 2.7 units with full motion. The global bWeaponBob setting was unavailable. We default to the reduced 0.27-unit dip and expose the full value through `weaponBob=1`. Render frames interpolate the offsets between prediction ticks. Scoped view suppresses both offsets. The original weapon-specific velocity blend and precision transition timing remain unverified.

## Ladder movement

`Engine.u` Actor lines 91–102 assign index 9 to `PHYS_Ladder`. The third-person physics nodes 478 and 481 map index 9 to child 1, which leads to the ordinary idle and movement branches at 232 and 236. These use 3D velocity. Ground movement takes the parallel 2D branches at 234 and 238. Searching 4,734 animation sequence names in 54 supplied Animation packages yielded no specific player ladder clips. The two named mid-cover climbs are NPC animations.

The client infers contact from a nearly stationary horizontal position on the ladder axis, airborne status and vertical speed within the simulation's climbing range. It drives the ordinary movement branch with vertical speed. At 300 units per second the upright climb uses the run branch. Forward ascent, backward descent and the two-unit axis tolerance are estimates. A stopped player uses the equipped weapon's ready posture.

## File format and checks

* `.pose` is the same little-endian PSE1 layout as the lobby. Its header supplies vertex, matrix and clip counts. Each vertex stores an XYZ bind point, four byte joint indices and four float weights. Each clip stores a 16-byte name, uint32 sample count, float duration and frame-major row-major 3×4 float transforms. The last transform in each frame is the rigid weapon socket.
* `.bones` lists matrix names in order for inspection. The runtime reads the binary files.
* `.motion` starts with MOT3 and uint32 values for the skeletal bone count, spine pivot index and helper index. Next come 144 float speeds ordered by AR/PT/KN/GN/SMG/SR, Walk/Run/Sit and the eight directions above. Each bone stores a uint32 parent index, uint32 upper-body flag and float XYZ bind pivot. The final array is weapon × up/down × bone. Each element is an XYZW quaternion and XYZ translation as seven floats.
* `.actions` starts with ACT1, uint32 skeletal bone count and uint32 clip count. The fourteen clips follow the table order, standing before crouching. Each stores uint32 index and key count, float duration and blend time, then one seven-float XYZW and XYZ offset per key and bone. The weapon inherits its helper's offset.
* `.grenade` uses ACT1 with five pairs in stage order. Select and idle use the original rate. Pull and throw play at 1.5× and the held loop at 2×. Each stage uses a 0.15 s blend. MOT1 banks retain the three original weapon groups and 98 movement clips. MOT2 banks retain four groups and 124 clips.
* `.smg` and `.sniper` store eight and twelve ACT1 actions. With MOT3, the MP5 and TRG21 actions are relative to their own standing and crouched ready clips. The aim profiles are SubMachineGun and SniperRifle respectively. Install the movement files together to keep these references consistent.

The source comparison checks four poses per M4A1, USP45 and Gurkha model, including the moving crouch. All body and weapon coordinates agree with the independent baked geometry within 0.0001 mesh units. The native sampler test exercises 2,160 directional selections, 90 jump trajectories, 252 action socket positions, climbing, aim, player isolation, weapon rigidity and fallback. The supplied preview data activate extra hair motion on Leona and Viper.

## Radio hand signals

The original SA2Pawn script maps Z, X and C menu commands to Go, Backup, No, OK and Hold in lines 5943–6043. The replacement uses this mapping. The V menu currently sends voice and text only. The active HUD also references localized list entries in SA2GFxHUD_RadioChat lines 130–152. Their individual signal values remain unverified.

SA2Pawn lines 3917–3926 and 6063–6135 gate gestures on the current action and distribute the visible signal to all players. The client and server use the same ACT1 `.radio` bank of 60 clips per family, ordered by movement group, gesture and stance. The converter selects the matching AnimSet because C4 and GN share a crouched OK name on the male rig. On the female rifle Go clip, the original additive tracks differ from their target by up to 0.00272 mesh units on two foot IK helpers. The converter keeps the authored additive keys.

The server freezes the starting stance and advances the sequence at 60 Hz. Firing, weapon changes, reloading and an active grenade throw cancel the gesture. The reconstructed playback uses the third-person sequence duration, a 0.15 s blend in and a 0.25 s fade out. First-person playback uses the server-confirmed gesture and advances between snapshots. The original SA2Weapon script at lines 5021–5048 plays a weapon sequence and its matching arms animation. Run `python3 tools/hand_signals.py` after generating the weapon rigs to export the five commands for each of nine weapons. Each clip has 41 or 46 samples at 30 Hz. The active game uses the full first-person duration while the server fades the third-person pose. Local input latency and interruption behavior remain approximations.
