# Special 1 and third-person knife attacks

The stock M4A1 and USP45 have no right-button zoom or alternate shot in this loadout. The Gurkha supports a held alternate attack. Applying a fixed 61° world view, 66° weapon view, view-model translation or reduced mouse sensitivity to both firearms would be a local invention.

## Reproduce the checks

```sh
python3 tools/secondary.py --inspect
python3 tools/secondary.py
python3 tests/test_secondary.py
```

The first command prints JSON for 70 weapon configurations, their class-default chains, sight profiles, reticles, rifle parts and Gurkha clips. It reads local packages without executing the client. The second builds only third-person Gurkha attack data. The tests also need the [base character models](models.md) and [Gurkha model](sidearms.md). Use `--game` for an extracted `SA2Game` root, `--archive` for the original ZIP or nested assets ZIP, `--out` to change the output directory, and repeat `--family` to limit conversion.

## Input path

The [controls table](controls-evidence.md) links `KeyCombat4` to `KEY UI_FSpecial1` in `SA2Game.u` export 24904. `SA2OptionCBT.upk` movie 5 contains the Korean label `특수기능1` (Special function 1) and a separate `정조준 옵션` (precision aim options) label. The default mouse association is inferred from tutorial input events. The command can be rebound.

`Engine.u` class PlayerController lines 2790–2798 route alternate fire to mode 1. `SA2PlayerController` lines 2760–2779 in `SA2Game.u` forward the action. `SA2Weapon` lines 3500–3544 consume precision-sight input and return immediately if the optic is unavailable. Its lines 2029–2032 require the assembled weapon to expose `Crosshair_Socket`. `SA2WeapParts` lines 413–439 search the attached parts and the weapon mesh. `SA2PlayerInput` lines 110–132 adjust look speed when the weapon is actually zoomed.

| Weapon | Evidence in SA2Game.u and SA2GameWeapon.u | Original multiplayer archetype |
| --- | --- | --- |
| M4A1 | Rifle defaults 36961 inherit precision mode 1 from 29204. Bayonet defaults 35388 give mode 1 no firing state. The bayonet uses mode 2. Weapon-specific defaults 277 preserve these choices. | `SA2Weapon_M4A1.upk` 127 has an empty mode 1 animation with zero duration. Primary lasts 0.10805 s. Body1 69, Body2 73, Barrel 53 and Magazine 81 lack the required socket. |
| USP45 | Pistol defaults 36945 clear the zoom modes and precision profiles and set firing state 1 to None. Weapon-specific defaults 237 preserve this. | `SA2Weapon_USP45.upk` 25 contains one firing sequence, a 0.108 s semi-automatic primary. |
| Gurkha | Melee defaults 36484 clear zoom and route both modes to custom attacks. Weapon-specific defaults 221 preserve this. `SA2WeapMelee` lines 637–675 recheck held Special 1 after the refire timer. | `SA2Weapon_Gurkha.upk` 23 gives primary contacts at 0.25996 and 0.85996 s over 1.16384 s. Alternate deals 250 base damage at 0.45 s over 1.08 s. See [weapon logic](loadout.md). |

## Optics and variants

The stock rifle can accept sights. Body1 export 69 has a `PartType_Sight` override that changes `AR_M4A1_Upper_000_L0` to `AR_M4A1_Upper_000_Rail_L0_Flip`. The replacement has `DotSight_socket`. Sight parts 91–95 attach there. `Weapon/Weapon_Original/Parts_Asset/DotSight/DotSight_00.upk` contains five matching LOD0/LOD1 mesh pairs at 55–64, crosshair sockets 65–69 and diffuse textures 70, 81, 90, 99 and 106. These optics are available in the UE3 package. I found no matching DotSight PSKs in the supplied assets ZIP.

The separate M4A1C at export 130 includes sight 91, a silenced barrel, foregrip and side accessory. Its one precision profile specifies a 0.2 s transition and 50° world, 20° weapon and 18° firing FOVs. The stock archetype's four **optional** profiles have the following values. The equipment system can modify the profile index separately through `SA2WeapIntStatModComponent` lines 76–79, so the table does not assign each profile to a particular optic.

| Index | World FOV | Weapon FOV | Firing FOV |
| ---: | ---: | ---: | ---: |
| 0 | 38° | 20° | 18.2° |
| 1 | 50° | 25° | 20° |
| 2 | 57° | 22° | 18.3° |
| 3 | 31° | 20° | 18.6° |

All four use 0.2 s transitions, a 0.075 bob rate and hide the front sight and laser socket after 0.15 s. `SA2Weapon` lines 2090–2255 freeze the weapon and arms at the first idle sample, align the two sockets and animate the FOV and depth of field. Lines 3324–3466 implement click or hold mode, cubic translation and rotation interpolation. The aimed fire state pulses the weapon FOV over the primary animation duration. No additional first-person aim clip is required. The alternate Gurkha track is already in `Gurkha/motion.txt`.

`SA2WeaponSet_M4A1.upk` references sights 001–004 on the Desert, Black, Evolution, CamoNavy, DNA, Helix, Hexagon and Sandstorm presets. The local catalog includes eight explicit precision-sight variants, AK47C, CM901C, FamasC, M249C, M4A1C, M870C, MP5C and P90C. Separate sniper defaults use scope mode, including TRG21 with target FOVs 20° and 7° and PSG1 with 20°. These are archetype references, without evidence of the original account's selected equipment.

For future optics, `SA2GFxHUD_CustomAim` lines 80–128 switch to the named reticle only during precision aim. `SA2HUD.upk` movie 51, root sprite 18, contains `ACOG_Aim`, `Comp_Aim`, `EOtech_Aim` and `reflex_Aim`. Their atlas is texture 178. The corresponding [sprite reader](ui.md) subimages are 2, 6, 10 and 14. No optional sight models or reticles are written by this tool.

## Third-person Gurkha streams

`WeaponAttachmentProperties.upk` export 204 references states 51 and 52. Their inherited actions are `EACTION_FIRING` and `EACTION_FIRING_ALT`, each with a standing and crouched additive clip and a 0.15 s blend. The source animation packages are `Anim_PC_Third_Male.upk` and `Anim_PC_Third_Female.upk`. Each pair of numbers below identifies the live additive sequence and its linked full target pose.

| Output rows | Source sequence | Male | Female | Source frames | Source duration |
| --- | --- | --- | --- | ---: | ---: |
| 0–19 | ADD_W_Fire1_GurkhaKN | 2340 / 2815 | 2013 / 2527 | 40 | 1.3 s |
| 20–39 | ADD_W_Sit_Fire1_GurkhaKN | 2347 / 2820 | 1995 / 2504 | 40 | 1.3 s |
| 40–55 | ADD_W_Fire2_GurkhaKN | 2313 / 2818 | 2017 / 2530 | 32 | 1.1 s |
| 56–71 | ADD_W_Sit_Fire2_GurkhaKN | 2316 / 2821 | 1999 / 2507 | 32 | 1.1 s |

Each of the 18 files under `build/assets/secondary` is named `soldier.frames`, `red-soldier.frames` or `characters/KEY/soldier.frames`. Each holds 72 rows of little-endian float32 XYZ vertices in the same order as the corresponding `Gurkha` body stream, including legs, attachments and the last 5,922 knife vertices. Both standing and crouched poses use the original weapon socket on the animated hand.

The converter checks that each source target equals the local additive rotation multiplied by the local reference rotation, with the local translations summed. It applies those same deltas to the standing or crouched ready pose. The original crouch reference is a moving pose with higher hips. Using the ready stance keeps the rendered player at the existing stationary crouch height. Sampling retains both endpoints and fast swing keys while halving storage. The full set uses about 787 MiB. These baked poses omit UE3's continuous locomotion blending. Live camera behavior, network timing and server-selected equipment remain unverified in the original client.

### Optional sight in v0.1.62

Run `python3 tools/precision.py` to export the original M4A1 flip rail and sight 000. The exporter resolves the two reference skeletons, adds the sight bone and relative eye offset to the rail socket and negates the sum for the first-person transform. It separates the retractable post from the upper and the two glass sections from the housing. Both sight sounds come from SA2_Weapon_AR_PrecisionSight.

The Control menu equips this attachment on the standard rifle. We select profile 0 because the original account and equipment modifiers are unavailable. SA2PlayerInput lines 52–60 scale look speed by current FOV divided by default FOV. SA2Weapon lines 3374–3409 supply the cubic translation, rotation and post timing. The glass tint, dot rendering and firing pulse curve are approximations. The flip rail uses the stock charging handle translation from joint 3 during first-person equip. Aimed depth of field, inventory customization, other rifles and full M4A1C configuration remain incomplete. Shot spread and damage still use the original stock simulation in this project.

The reflex sight projects a radial dot using the camera ray at the rear lens. The housing writes depth first, so the dot disappears behind the rim during alignment. The glass blends over the scene without writing depth. The center stays in focus at full aim. The coating and reticle brightness are tuned visually.

In Bomb Mission, the spectator camera uses the teammate's ADS1 state. A camera cut takes the current sight position immediately. While staying on the same player, a change in aim plays the corresponding sound and moves the sight over 0.2 seconds. The transition starts on receipt of the server update. The protocol reports aim state without an animation timestamp, so the spectator can lag the player by network and snapshot delay.
