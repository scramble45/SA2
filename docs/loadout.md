# M4A1, USP45 and Gurkha source notes

The supplied multiplayer archetypes give the USP45 a 12-round magazine and 36 reserve rounds. A Gurkha primary attack checks for contact twice during one animation. The secondary attack checks once. The timings below use the default game speed and Unreal world units.

## Reproduce the extraction

Run these commands from the project root with the local files described in [archive evidence](archives.md). The extractor uses Python 3, NumPy, the existing UE3 reader and FFmpeg.

```sh
python3 tools/loadout_audio.py --inspect
python3 tools/loadout_audio.py
python3 tools/scripts.py work/SuddenAttack2/SA2Game/Script/SA2GameWeapon.u --class SA2WeapMelee_Gurkha --lines 1:47
python3 tools/scripts.py --class SA2WeapPistol --lines 1:29
python3 tools/scripts.py --class SA2WeaponLogics --lines 366:403
python3 tools/scripts.py --class SA2InventoryManager --lines 122:284
```

The first command prints the original float values, animation names, cue references, ammunition and mode data as JSON. The second writes 53 WAVs and the three-column manifest `build/assets/audio/loadout.txt`. Use `--content` to point to a different extracted `SA2Game/Content` and `--output` to select a different assets directory. The [main audio bank](audio.md) keeps its own `clips.txt`.

## Weapon values

Both base exports are under `SA-RE/Archetypes/AT_Original/Weapons`. The table rounds float32 values for readability. All damage figures are raw values before target-specific adjustments.

| Property | USP45 | Gurkha |
| --- | --- | --- |
| Package and export | `SA2Weapon_USP45.upk` 25 | `SA2Weapon_Gurkha.upk` 23 |
| Group | 2 | 3 |
| Attack | Semi-automatic, primary only | Custom primary and secondary |
| Projectile model | Instant trace | Delayed traces |
| Trace range | 5,730 | 120 |
| Base hit damage | 38 | 70 primary, 250 secondary |
| Hit momentum | 28,000 | 10,000 primary, 15,000 secondary |
| Time between attacks | 0.108 s minimum between presses | 1.16384 s primary, 1.08 s secondary |
| Contact after attack begins | At firing | 0.25996 and 0.85996 s primary, 0.45 s secondary |
| Draw duration | 0.778 s | 0.681 s |
| Partial and empty reload | 2.472 s each | No ammunition consumed |

`SA2Game.u` class defaults for rifle, pistol and melee appear at exports 36961, 36945 and 36484. They assign groups 1, 2 and 3. `SA2PlayerController` lines 2467–2478 corroborate the same order. `Final_F5min_P.umap` export 28 contains three startup inventory entries. Its group 3 directly references the base Gurkha. Group 2 points to `First5Min_AI.upk` export 342, a separate campaign USP45 with 99,999 total rounds and the same attack, draw and reload durations. Ordinary multiplayer uses the 48-round base value. The campaign's M4A1 also has a separate [archetype](scripts.md).

`SA2Weapon` lines 591–605 load the magazine and subtract its contents from the total. Lines 857–860 use the fire animation duration times the pawn's fire rate multiplier. `Default__SA2Pawn` export 4716 sets that multiplier to 1. The weapon's `FirstPersionAnimSpeed` defaults to 1 at export 29204. Lines 1011–1065 use it when scheduling animation completion. `Engine.u` class `Weapon` lines 1116–1118 return the range. `SA2Weapon` lines 2714–2725 construct the trace, lines 2913–2924 start damage from `InstantHitDamage`, and lines 5177–5180 supply the base range multiplier of 1. The shop display ratings differ from hit damage. Bone weighting, armor and randomness are separate [pawn calculations](scripts.md).

## Attack and reload behavior

**USP45.** The base `FireModeTypes` entry is `WFT_SemiAutomatic`. `SA2WeaponLogics` lines 42–52, 246–309 and 366–403 end the current trigger action after its interval and allow a new press to interrupt the 0.516 s postfire animation. `SA2WeapPistol` lines 8–28 restrict the normal held-key check to automatic pistols, then explicitly recheck held input after equipping or reloading. The `ShouldFireOnRelease` flag also appears on the pistol. The script describes `FireOnRelease` at `SA2Weapon` lines 2412–2418 as an AI hint. The human firing path supports one shot per press.

When the magazine empties with ammunition remaining, the firing state starts a reload. `SA2Weapon` lines 2620–2636 and 2684–2693 choose reload 1 for a partially loaded magazine and reload 2 for an empty one. The `SA2AnimNotify_Reloaded` script lines 3–13 call `WeaponReloaded`, whose lines 3928–3955 transfer the smaller of available reserve and missing magazine capacity. `SA2WeaponLogics` lines 456–492 keep normal fire locked until the magazine animation finishes. Consequently the reload notification and the action end occur at different times.

| Action in `Anim_PC_FP_USP45.upk` | Export | Original length | Sound offsets on weapon clock | Ammo transfer |
| --- | ---: | ---: | --- | ---: |
| `FP_Select_USP45` | 47 | 1.166667 s | Rattle 0.110031, bolt 0.333429, rattle 0.433457 | — |
| `FP_Reload1_USP45` | 45 | 3 s | Clip out 0.189520, clip in 1.219520 | 1.768856 s |
| `FP_Reload2_USP45` | 46 | 2.466667 s | Clip out 0, clip in 0.761643, bolt 1.803892 | 1.903441 s |

Offsets in seconds are the animation notification time multiplied by the gameplay duration and divided by the original sequence length. The shot animation at export 44 ejects its shell at time zero. Its first-person shot sound comes directly from the weapon archetype. For the base M4A1 the same calculation gives transfer times of 2.522340 and 2.207064 s from `Anim_PC_FP_M4A1.upk` exports 99 and 100. Both end at 2.916 s.

**Gurkha.** `SA2GameWeapon.u` contains the weapon-specific `SA2WeapMelee_Gurkha` script at export 928. Lines 5–46 schedule a first contact from `ProcessIntantFireTimes`. Only mode 0 schedules another contact, adding the archetype's `SecondFireInterval` of 0.6 s to the first contact. That value overrides the class default of 0.7 s. The second callback sets the pawn's fire sequence to 1 and calls the same hit routine. Putting the weapon down clears both timers. Play one primary attack sound for the combined animation.

`SA2WeapMelee` in `SA2Game.u` lines 35–38, 151–219 and 311–404 calculates a fresh trace at each contact. The class default at export 36484 gives a five-degree factor and two four-element spread arrays. Primary samples yaw offsets of 0°, −12.5°, −2.5° and +2.5°. Secondary samples pitch offsets of 0°, +12.5°, +2.5° and −2.5°. The ordinary non-area path selects a result from the rays. The four samples are alternatives for one contact. Lines 630–675 stop the previous sound when switching and check held primary or special input after the refire timer clears.

## Shot timing and spread

The replacement server evaluates movement and weapon actions at 60 Hz. The first rifle shot starts a fresh 0.10805 s interval. During a continuous burst the server carries the fraction of a tick left over from the last interval, so the first four shots fall on ticks 0, 7, 13 and 20. Releasing the trigger and waiting clears the carry. A fresh pistol press starts a full 0.108 s timer.

A single reload tap during the firing interval survives until the refire timer ends. Selecting another weapon cancels that request. An empty magazine automatically reloads at the end of the firing interval when reserve rounds remain. See `SA2WeaponLogics` lines 159–238 and 366–393 and `SA2Weapon` lines 3800–3812. A held USP45 trigger can fire once on the tick its draw or reload completes.

`Engine.u` class `Weapon` lines 1095–1106 calls `AddSpread` for adjusted aim. `SA2Weapon` lines 4656–4749, 4751–4778 and 4807–4981 define the shot direction and the movement and firing contributions. `SA2PlayerController` lines 1737–1749 advance these values on the authority. The following fields come from the three multiplayer weapons’ `PerturbData`, with common defaults from `SA2Game.u` export 29204.

| Parameter | M4A1 #127 | USP45 #25 | Gurkha #23 |
| --- | ---: | ---: | ---: |
| Standing or walking | 0.10 | 0.30 | 0 |
| Running | 0.20 | 0.40 | 0 |
| Crouched | 0 | 0 | 0 |
| Increase per shot | 0.32 | 0.60 | 0 |
| Recovery per second | 2.08 | 1.91 | 1.80 |
| Minimum spread | 3 | 5 | 1 |
| Vertical reversal threshold | 10 | 30 | 0 |

The movement contribution approaches its target at 3 units per second. Reloading, jumping and ladder movement reset it to 2 before that adjustment. Simply walking off an edge skips the jump reset. The firing contribution rises once per shot, up to 1. The larger contribution is multiplied by 1.8 when falling or climbing. The script multiplies this value by 40, caps the addition at 200 and adds the weapon minimum. The three nonzero `nMaxPerturb` fields enable these calculations. They do not cap the result.

At 1,000 units a settled rifle can deviate horizontally by 7 units standing, 11 running or 3 crouched. Up to a width of 25, the vertical offset is sampled independently over the same range. Larger widths accumulate vertical offset, reversing when the previous offset exceeds the weapon threshold. The Gurkha uses one adjusted aim per contact as the basis for the four alternative rays. See `SA2WeapMelee` lines 175–179 and 329–352.

## Hit resolution and armor

`SA2Weapon` lines 3147–3184 stop at the first valid living pawn. Lines 2904–2924 reject friendly damage after tracing. The server therefore lets a teammate or protected player block a shot without taking damage. A Gurkha contact also stops after the first valid pawn, following `SA2WeapMelee` lines 456–476 and 550–558.

The friends server makes two deliberate changes for sniper rifles. A stationary, grounded shooter with the scope up fires through the reticle center on every shot, including follow-ups. TRG21, Dragunov, PSG1, SSG69 and WinchesterM73 rounds continue through aligned enemies at full damage. The server rolls damage once per body in front-to-back order and stops at solid cover, a teammate, a protected player or maximum range. Penetrable scenery still uses the map's material limits. Each victim receives a separate hit event and kill credit when lethal.

`SA2Pawn` lines 4873–4904 and 4912–4983 apply a factor between 0.8 and 1.2 and a body weight. `SA2PlayerController.ServerTakeDamage` at line 3751 and `SA2Pawn.TakeDamage` at line 4106 receive an integer. The server truncates the weighted hit before armor. `SA2DamageWeightTables.upk` exports 2 and 3 give the same weights for the male and female tables. The dedicated server tests 23 named spheres per skeleton. The head multiplier is 2.1, spine and pelvis 1, clavicles and upper arms 0.8, hips 0.4, forearms and knees 0.3, and hands, feet and toes 0.2.

Run `python3 tools/hit_nodes.py` after exporting movement. Each gender uses its blue01 reference skeleton. The test in `tests/test_hit_nodes.py` compares the animated centers with all 18 character banks across every frame of 176 movement clips. The largest observed difference was below 0.00002 world units before runtime blending. The server reuses the client movement evaluator with separate history per fighter, including aim, stance, stride, jumping and equipment. The world transform uses the same 0.7 mesh scale and vertical offset as the renderer. Radii are interpreted as world units. The first intersected sphere stops the trace and overlapping spheres are ranked by priority then distance. This overlap rule is inferred. The original native tie-breaking, weapon recoil offsets, network interpolation, corpse collision and exact wall geometry remain unverified. Older local hosts missing both tables use the three-box fallback.

`SA2GameWeapon.u` defaults 277, 237 and 221 reference damage types in `DamageTypes/SA2DamageType.upk`. M4A1 #40 and USP45 #26 inherit armor absorption from `SA2Game.u` export 2608. Gurkha #19 explicitly disables it. The Gurkha head type #20 inherits the same exclusion from #17. **Both knife attacks bypass armor.**

For a firearm hit in location 2 (spine, neck, clavicle or upper arm), any positive armor absorbs 60–70% of incoming integer damage up to 100 points, even when the vest has less than one point remaining. The server subtracts the integer part of the absorption from damage and its full float value from armor, bounded below at zero. See `SA2Pawn.AdjustDamage` lines 2222–2261 and `Core.u` class `Object` line 683 for integer subtraction. `SA2GFxHUD_HPAndAmmo` line 142 displays the integer part. The fractional balance stays on the server. The existing SA2R4 snapshot and hit messages retain their field layouts.

The supplied `SA2Game.u` and `SA2GameWeapon.u` scripts show no override of the constant range multiplier. Shots retain full damage up to the weapon’s trace limit. The rifle and pistol have weights of 245 and 150. `SA2Pawn` lines 635 and 5808–5816 expose a native movement calculation and a weight getter. `SA2PlayerController` line 3316 passes no explicit weight. The example jump penalties at lines 3493 and 3496 of `SA2Pawn` are commented out. The server leaves movement speed unchanged because the supplied scripts do not give a conversion from weight to speed.

To inspect the settings and run the focused regression from the project root with prepared map assets, use the following commands.

```sh
python3 tools/scripts.py --class SA2Weapon --lines 4656:4749
python3 tools/scripts.py --class SA2Pawn --lines 2222:2261
python3 - <<'PYTHON'
from struct import unpack_from
from tools import models, loadout_audio
base = models.SOURCE / 'Archetypes/AT_Original'
for name, index in [('M4A1', 127), ('USP45', 25), ('Gurkha', 23)]:
    pkg = models.Package(base / 'Weapons' / f'SA2Weapon_{name}.upk')
    data = loadout_audio.tagged(pkg, index, 'PerturbData')
    key = 'fPerturbIncreaseSpeedFire'
    data[key] = unpack_from('<f', data[key], 4)[0]
    print(name, data)
pkg = models.Package(base / 'DamageTypes/SA2DamageType.upk')
for i in (4, 17, 19, 20, 26, 31, 40, 41):
    print(i, pkg.exports[i].name, pkg.exports[i].archetype,
          pkg.properties(i)[0].get('ArmorAbsorbDamage', 'inherited'))
PYTHON
g++ -std=c++17 -O2 -Wall -Wextra -Iserver tests/loadout.cpp -o /tmp/sa2-loadout
/tmp/sa2-loadout
```

The tests check burst timing, transition ticks, spread, fractional armor, friendly obstruction, damage and compatibility. The server uses its own random number generator and floating-point vectors. Exact UE3 random sequences, rotation quantization and frame scheduling remain unverified.

## Selection

- `SA2InventoryManager` lines 40–75 and 122–213 sort by group and remember the last index per group. Repeated selection cycles items in that group. The three-item loadout has one item per group.
- Lines 215–284 throttle previous and next requests to one per 50 ms. They wrap around a list filtered by `HasAnyAmmo`. `SA2Weapon` lines 2531–2542 let number selection include an exhausted weapon. A knife remains in the wheel list because both shot costs are zero.
- Lines 758–793 remember the last weapon and use a different best weapon as fallback for the previous-weapon shortcut.
- `SA2Weapon` lines 1443–1469 immediately call `WeaponIsDown` and return zero despite the archetypes' 0.01 s `PutDownTime`. Only the new item's draw duration contributes a scheduled delay. The base rifle draw takes 1.161 s. Lines 4021–4066 allow an interrupted draw and start a reload on selecting an empty firearm with reserve.

## Effect identifiers and checks

| Keys | Source |
| --- | --- |
| `usp-shot`, `usp-near`, `usp-far` | `SA2_Weapon_USP45` waves 43, 42, 41 |
| `usp-equip`, `usp-reload`, `usp-empty-reload` | Compositions of the USP45 animation notification cues above |
| `usp-dry` | `SA2_Weapon_Anaconda` wave 43, referenced by the USP45 empty sound |
| `knife-equip`, `knife-slash1` through `knife-slash3`, `knife-stab1` and `knife-stab2` | `SA2_Weapon_Kurkha` waves 20, 15–17 and 18–19. The sound package uses this spelling. |
| `knife-hit1` through `knife-hit4`, `knife-hurt1` through `knife-hurt3`, `knife-head1` and `knife-head2` | `SA2_Char_Hit` cues 18, 16 and 17 |

The USP45 third-person graph uses 100 to 2,000 units of attenuation and a 150 ms delay on the distant branch. The exported distant wave leaves that delay for playback. Selection and reload mixes keep the natural end of each cue, including any decay after the action completes. The first-person shot preserves two distinct recorded channels. Mono sources are decoded into both channels for runtime panning.

A second build in a separate directory reproduced every WAV and the manifest byte for byte. All 22 files contained signal in both channels at 44,100 Hz, 16-bit stereo. The original `clips.txt` hash remained unchanged during extraction. These results establish local data and script behavior. UE3 mixer modulation, real-time input and hit registration against the original executable remain unverified.

## Reticle

`SA2GFxHUD_Crosshair` lines 294–297 select one of ten frames. `SA2Weapon.GetDynamicPerturb` lines 4964–4982 return the larger of motion and firing spread on the current weapons. The client multiplies that value by ten, truncates and clamps to a frame index from 0 through 9. It updates once per local gameplay tick and reconciles with the server's SP1 spread values when available. Older servers provide only the shot count. A delayed acknowledgement can delay the visual kick. The static dot and custom crosshair controls retain their own layouts.

## Multiplayer weapon catalog

Run `python3 tools/weapon_catalog.py > work/weapon-catalog.json` to inspect explicit overrides in the 33 original multiplayer weapon packages. Each record includes its package and export index. Of the 78 records, 12 are bot variants. The remaining records include equipment and cosmetic variants. This inventory does not indicate which weapons can be equipped in a match.

An absent field can be inherited. For example, AK47 export 134 omits the fire mode array, while USP45 export 25 supplies it. Keep zero-duration animation slots in place so the attack indices stay aligned. Grenade projectile damage requires inspecting the projectile separately.

## AK47 and M4A1 first-person assembly

Run `python3 tools/ak47.py` after extracting the game packages. The converter joins the four base AR_AK47 component meshes with their matching 000 diffuse textures. The upper, barrel, stock and magazine produce 30,669 triangle vertices. The seven animated bones in the original animation set bind by name to the 13-bone weapon skeleton, leaving its unweighted accessory sockets in the bind pose. Two independently animated magazine bones handle the magazine exchange.

The AK47 uses 524 paired weapon and hand samples from the standard grip animation set, including 35 frames of recovery played over 1.319 seconds. The older 173-sample set remains a fallback for existing installations. Each of the 18 sleeve models has a point index and weighted bind offsets into the shared 89-bone hand animation. This keeps the original sleeve textures and triangle order. The first-person draw path is exercised by `make check-render` in Warehouse. Captures named `ak-<family>-<stage>.ppm` show idle, selection, firing and both reloads in sequence for Eagle Eye and Leona.

The M4A1 uses 566 paired samples including 60 recovery frames over 1.524 seconds. Its eight animated bones drive the bolt and magazine. Twelve blended transforms preserve the original magazine seam weights. The shared hand rig replaces 18 baked M4A1 sleeve streams in the distribution. Use the updated client with this smaller package. Older data still works with the updated client, with the original baked sleeve streams loaded on demand.

Select AK47, M16 or M4A1 in Inventory → Weapons before joining a room. The selection lasts until the client exits. The AK47 uses export 134 with 85 base damage, 7,750 range, a 0.12001 s fire interval and 30 rounds plus 150 reserve. Both reloads last 3.024 s and transfer at 2.646 s. The sound bank includes two local shots, three nearby shots, distant fire, selection and both reloads. The third-person attachment and emitters use the rifle socket rotation and translation from the standing and crouched firing clips. The AK47 uses its own barrel and ejection sockets with the shared rifle particle systems. Older game data lacks the AK47 card and displays the M4A1 for remote rifle users.

## G400 simulation

The local game scripts and packages supply these game-unit values for the standard multiplayer G400. The server simulation in `server/grenade.hpp` can be exercised independently with `tests/grenade.cpp`. The match server supports one grenade per spawn through the G4 extension. With the G400 files installed and a G4 server, press 4 to equip, hold Fire to pull the pin and release Fire to throw. The grenade key is rebindable. The client plays the five original hand clips, shows remaining grenades and plays the team voice line, throw, bounce and explosion sounds. Remote players use the grenade aim profile, 26 movement and ready clips, and standing and crouching actions from the grenade attachment. Older movement banks fall back to the previous weapon stance. The standard blast uses its original sprite sheets and sampled curves.

Run `bash tests/grenade.sh` after rebuilding the client and server. Run `bash tests/grenade.sh --proton` to test the packaged Windows build on an isolated display. The isolated Warehouse test equips the grenade, opens and closes the menu during the hold, releases at the floor and checks the kill feed and rifle ammo.

* `SA2Weapon_G400.upk` export 37 supplies the selection (0.5146 s), pin pull (0.612 s), throw (0.625 s) and hand release (0.15 s). Export 41 is the standard projectile. Export 43 is the test projectile.
* `SA2Game.u` ScriptText 39532 starts the projectile at the pawn's view position. An early release waits for the pin animation. Holding the pin out does not start the fuse.
* `SA2Game.u` default object 26321 and ScriptText 39330 supply the 2 s timer plus 0.012 s adjustment, 1,800 launch speed, movement bonus, wall response, cover trace and damage curve. The trajectory preview advances in 50 ms slices using a quarter acceleration displacement term and Z acceleration of −2,000. The replacement divides each clear slice into three sweeps for the 60 Hz match. Contact within a slice is approximate.
* `SA2GameWeapon.u` default component 16 uses a cylinder of radius and half height 0.2. The replacement uses its bounding box. The simulation excludes teammates, permits self damage and computes the raw 260 damage out to 100 units with linear falloff to zero at 400. The server sweeps against active enemy cylinders at the start of each tick. Following `SA2Proj_GrenadeBase.IgnoreCollideActor`, an enemy contact multiplies velocity by 0.65 once per crossing. The grenade passes through teammates unchanged. Special map volumes and native UE3 physics are outside this test.

* `SA2DamageType.upk` export 12 enables DoubleRadiusDamage. `SA2Pawn` lines 4070–4097 apply a second pass only if the victim survives. Each pass uses the inherited armor absorption rule for an empty bone name. Grenade damage can outlive its thrower (lines 4137–4145). Disconnecting removes outstanding projectiles. The one-per-spawn allowance is a replacement match rule.

Inspect the script with `python3 tools/scripts.py --class SA2Proj_GrenadeBase` and `python3 tools/scripts.py --class SA2WeapGrenade`.

## M16

Select M16 in Inventory → Weapons or launch with `--primary M16`. Refresh the local game data with `python3 tools/ak47.py`, `python3 tools/inventory.py` and `python3 tools/loadout_audio.py`. The inventory card uses WeaponImage_1. The client uses the original four base components, 29,721 triangle vertices and five weapon joints with the shared sleeve bindings.

SA2Weapon_M16 export 21 gives 64 base damage, 7,430 range, a 0.108 s fire interval, a 1.221 s draw and 30 rounds plus 150 reserve. The three-second reload transfers at 2.541177 s for a partial magazine and 2.596238 s for an empty one. After the fire interval, the M16 plays FP_PostFire_M16 for 1.02 seconds. SA2WeaponLogics.FireAutomaticPostFire allows another shot to interrupt this sequence. Third-person movement uses the shared rifle poses.

## Firing camera

SA2WeaponLogics.ProcessFireFOV adds 0.35 degrees per shot up to three degrees. SA2FirstPersonCameraWork.StartZoom returns linearly to the selected field of view over 0.18 seconds. The firing effect option controls this and an 80 ms radial blur on the world image. The renderer uses six samples to approximate the original material with the packaged scale of 0.7, opacity of 0.6 and linear falloff. Low effect settings skip the blur. Server aim and spread remain independent of the camera effect.

### Cross Counter sightlines

The private server table for Cross Counter uses the C2 format. It keeps the player collision boxes for movement. For weapon traces, 302 of those boxes give way to 75,839 placed triangles around the trucks, fences, boards, doorways and nearby player blockers. The server checks these faces in groups of 32 and tests both sides. C1 tables on other levels continue to use box traces. Cutouts inside a masked texture still count as solid faces.

Run `python3 tools/penetration.py` after building collision. Run `make check-hit-nodes` to exercise a scoped Dragunov shot in both directions past the truck, a solid part of the truck and damage events for both teams with each weapon. Spawn protection and friendly blocking still apply. A stationary sniper loses movement spread when scoped. A quick follow-up can still have firing spread while the weapon recovers.

### Shooting through cover

`SA2Weapon.CalcWeaponFire` lines 3094–3126 trace the opposite face of the same component. Both materials must allow penetration and the distance through the component must be strictly below its entry material's threshold. Lines 2774–2784 process the impacts in sequence. Only transparent penetrations remove the entry effect and perturb the shot. The tested opaque materials retain the original ray and damage. The first live pawn still stops the shot.

Run `python3 tools/penetration.py` after generating collision. It resolves component overrides, material instances and parents against `FX_PhysicsMaterial.upk`. The current tables associate 469 collision boxes across nine arenas with uniform opaque cover. A ray uses the first entry and last exit of each component, so an angled shot may stop where a perpendicular shot passes. For example, Warehouse box 775 has a 1,000 unit limit while box 34 has a 55 unit limit.

The approximation uses server collision boxes. Ambiguous owners, mixed material limits, masks, transparent materials and unknown surfaces stay solid. Four arenas have no eligible uniform components. Older servers or local installs without the tables retain solid cover. Knife, movement, blast and visibility traces are independent.

### TRG21

The multiplayer archetype in `SA2Weapon_TRG21.upk` export 117 has a five-round magazine, 30 total rounds, 320 base damage and a 9,870-unit trace. The firing mode is manual. Its primary animation lasts 1.21 seconds, recovery lasts 0.98 seconds and equip takes 0.99492 seconds. Reloads last 3.18 seconds. Both magazine transfers occur 2.862 seconds into the action. The case ejection marker in animation 57 scales to about 0.535 seconds.

`SA2WeapSniper` selects the original 2048 × 1024 ScopeDefault image. Its two FOVs are 20° and 7°. `SA2PlayerInput` lines 110–132 divide mouse speed by four and seven respectively. The stock crosshair and enemy name disappear while using the sniper rifle. The server uses the 0.1-second Flash Zoom threshold from `SA2Game.GetKillDescription`. The firing spread reaches zero for a scoped stationary player on the ground. Shot recovery, zoom timing and movement checks use the replacement server's 60 Hz clock. With the rifle ready, a right-click starts the camera, overlay, sound and mouse scaling on the local input tick. Older snapshots preserve the latest predicted selection until its sequence is acknowledged. Matching acknowledgements leave the curve running. The server controls shot spread, zoom on the shot, reload and bolt recovery. Zoom queued during those actions still waits for a snapshot.

The camera interpolates the five sample sequences in `SA2FirstPersonCameraWork` lines 19–50 and 201–337. Export 37076 supplies the 11.904 ms lead-in for sequential zooms. Returning directly to level two skips that delay. Leaving level two takes 11.904 ms manually or 25 ms after firing. TRG21 export 117 keeps the overlay for 23.333 ms after a level-two shot. The curves use the original 85° samples and return to the selected base FOV at completion.

Run `python3 tools/trg21.py`, `python3 tools/inventory.py` and `python3 tools/loadout_audio.py` with the supplied data. The first-person model uses the five original L0 parts, including the scope mounted at Point_SCOPE, and 599 paired weapon and hand samples. Inventory image 5 is a visual match. The lens uses baked color and rim lighting. Lobby poses use the shared rifle setup. In matches the TRG21 uses SR strides and the SniperRifle aim profile. The bolt audio uses the first-person notify track. The current mix uses the stock TRG21 report for both sound styles.

Run `python3 tools/locomotion.py` followed by `python3 tools/hit_nodes.py` to generate the TRG21 third-person clips and server skeleton tables. The 12 WAProp_Sniper actions cover standing and crouched equip, reload, idle and firing, with separate zoomed idle and firing clips. The server records zoom at the instant of firing. Clients negotiating SS1 receive this flag even when zoom and fire occur in the same tick. On older SR1 servers the client falls back to the last visible zoom. Older client data without the .sniper files uses the shared rifle poses.

Run `python3 tools/weapon_fx.py` to refresh the TRG21 effects in `weapon-fx/bursts.txt`. Weapon exports 117 and 120 select sniper muzzle flashes 21564 and 21565 and casing systems 21572 and 21573. The third-person smoke emitter spawns three sprites per shot. The casing lives for one second after the bolt ejects it, including overlap with the next shot. The light uses the lower receiver socket. Older WF01 data falls back to rifle bursts. The three third-person muzzle systems also use `Env_FX_01.Distortion.M_Normal_01`. The renderer samples the signed normal XY and the linearized smoke mask, multiplied by particle alpha and the material's constants 3 and 5. The displacement is interpreted in framebuffer pixels, an approximation of the UE3 distortion pass. The two higher effect settings enable it when muzzle flashes are on. The first-person systems contain no such emitter.

## Magnum secondary

`SA2Weapon_Magnum.upk` export 16 uses the DesertEagle pistol class with its own eight-round cylinder and 48 rounds total. The semi-automatic attack takes 0.204 seconds and has a 0.624-second recovery animation. Draw takes 0.825 seconds. Both reload states use `FP_Reload1_Magnum` for 2.064 seconds. The ammo transfer at 1.81116 seconds comes from the reload notification on weapon sequence 37.

Run `python3 tools/sidearms.py --weapon Magnum` for the weapon and character motion. The original reload prop is visible in first person and excluded from the rigid third-person grip. Run `python3 tools/loadout_audio.py` for the six sound effects. The third-person shot cue in export 7 of the Magnum sound package references a distant shot from the Anaconda bank. That bank also supplies dry fire.

A peer opts into the MG1 snapshot field with `CQ_MG1` and may then send `CQ_Secondary Magnum` or `CQ_Secondary USP45` before joining. The mask follows any sniper fields and precedes the owner spread correction. Each bit identifies a Magnum loadout in snapshot order, including when the primary is in hand. Peers without MG1 see the standard pistol slot.

### MP5

The multiplayer archetype in `SA2Weapon_MP5.upk` export 119 specifies 30 rounds in the magazine and 120 in reserve, 52 base damage, a 6,950-unit trace and a 0.096-second firing interval. Draw takes 0.935 seconds. Both reloads take 2.52 seconds. Clips 74 and 73 transfer ammunition at 2.059703 and 2.249101 seconds respectively.

The first-person rig uses 522 paired samples from `Anim_PC_FP_MP5.upk`. The lobby and remote model omit the spare magazine. Third-person movement uses the SMG strides, ready poses and SubMachineGun aim profile. The SMG upper-body poses come from WAProp_SubMachinegun. Separate left-hand IK remains unverified. The muzzle uses systems 21562 and 21563, with pistol shells 21568 and 21569. The client requests MP5 replication before selecting the weapon. Older clients continue to see a standard rifle.

Run `python3 tools/locomotion.py` and then `python3 tools/hit_nodes.py` to build the eight standing and crouched SMG actions for each character and both server skeletons. Draw and reload follow their authored rates. Idle and fire loop with a 0.15-second blend. The five firing keys span four 30 Hz intervals, so automatic fire maintains the loop across consecutive shots. The final shot keeps the firing pose active for one clip duration, an estimate pending comparison with original playback. Clients with the older movement data fall back to rifle poses.

### Additional pistol replication

The server advertises `PT1`. Send `CQ_PT1` to receive the optional snapshot field and use `CQ_Secondary DesertEagle`, `CQ_Secondary Anaconda` or `CQ_Secondary B93R` before joining. The field follows MP5 and precedes ADS1. Two bits per player in snapshot order encode the choice, starting at the low end. Zero keeps the USP45 or MG1 choice, one selects Desert Eagle, two selects Anaconda and three selects B93R. The field is absent when all entries are zero. Legacy peers retain the base pistol presentation.

The original B93R archetype inherits automatic fire from SA2WeapPistol. Its 15-round magazine, 45 spare rounds, 0.096-second interval and separate partial and empty reload durations come from export 26. Crouching targets 0.1 movement spread. Desert Eagle and Anaconda require a fresh trigger press per shot and carry 7 + 35 and 6 + 30 rounds respectively. See [sidearm animation data](sidearms.md) for transfer timings. The client offers the three cards together when the pistol asset pack is installed.
