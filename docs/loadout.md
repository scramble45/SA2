# USP45 and Gurkha source notes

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

The first command prints the original float values, animation names, cue references, ammunition and mode data as JSON. The second writes 22 WAVs and the three-column manifest `build/assets/audio/loadout.txt`. Use `--content` to point to a different extracted `SA2Game/Content` and `--output` to select a different assets directory. The [main audio bank](audio.md) keeps its own `clips.txt`.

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
