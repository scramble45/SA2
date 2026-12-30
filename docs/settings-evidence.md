# Original graphics settings and death physics

This inventory covers the supplied revision 100701. A [local game directory](archives.md) contains the menu movie, UnrealScript source buffers and serialized settings commands. It does not include a saved GameOption configuration. The native graphics benchmark, exact gamma formula and the values inside the engine quality buckets remain unknown.

## Reproduce

Run from the project root after extraction. The first command prints graphics settings as JSON. The second writes the per-map environment table. The third prints the original physics asset shapes, joint settings, death clip durations and weapon impulse settings as JSON. All three use files from the local game directory. Pass `--game` to change that directory.

```sh
python3 tools/settings_evidence.py
python3 tools/settings_evidence.py --environment build/assets/environment.txt
python3 tools/settings_evidence.py --physics
python3 tools/scripts.py --class SA2OptionDataGraphic --lines 242:322
python3 tools/scripts.py --class SA2Pawn --lines 2953:3016
```

## Graphics panel

`SA2OptionCBT.upk` export 8 is the `SA2_Options_Graphic` movie. The reader checks the static assignments in its DoABC data without running the movie. The assignments include 33 button labels and a brightness slider. A resolution selector receives its items from `SA2Game.u` export 25081, the default object for `SA2OptionDataGraphic`. The 19 commands on that same object show how each choice is applied. The script is export 39283.

The table gives the original index order, starting at zero. The four-level labels are 상, 중, 하 and 최하. Character detail uses 높음, 중간 and 낮음.

| Field | Values in menu order | Original effect |
| --- | --- | --- |
| ResolutionType | 800×600, 1024×768, 1152×864, 1280×720, 1280×960, 1366×768, 1600×900, 1920×1080 | Sets ResX and ResY. A change prompts for confirmation for 15 seconds. Cancel restores the previous resolution. |
| ScreenMode | Borderless (테두리 없음), windowed (창 모드), fullscreen (전체화면) | Fullwindow and FullScreen flags are respectively 1/0, 0/0, 0/1. The fullscreen tooltip warns of possible tearing. |
| Brightness | 0–100, interval 1, live dragging | Sends `GAMMA <brightness> 1 3` immediately. |
| Quality | High, medium, low, lowest | Loads base and four specialized bucket families and updates the seven controls below. |
| MaxFPS | 120, 84, 62 | The menu labels establish the choices. The script reads the configured MaxFPSPreset array into MaxSmoothedFrameRate. The new fourth choice, `Uncapped`, skips the frame limiter. Existing indices are preserved. Use `--uncapped` for a single launch. Simulation remains at 60 Hz. |
| UsageShadow | On, off | Changes DynamicShadows and LightEnvironmentShadows together. |
| UsageAO | On, off | Changes AmbientOcclusion. |
| UsageLight | High, medium, low, lowest | BucketLightEffect 5, 3, 2, 1 |
| LevelDetail | High, medium, low, lowest | BucketDetailMode 5, 3, 2, 1 |
| TextureDetail | High, medium, low, lowest | BucketTexture 5, 3, 2, 1 |
| EffectDetail | High, medium, low, lowest | BucketDistortion 5, 3, 2, 1 |
| CharacterDetail | High, medium, low | SkeletalMeshLODBias 0, 1, 2 |

The panel exposes no independent vertical sync, anti-aliasing or anisotropic filtering control. The archive does not establish which of these features might have been configured internally. The shipping console commands are declared native in `SA2OptionData` lines 69–73. For example, mapping a numbered texture bucket to a particular mip size in the replacement renderer remains an approximation.

### Presets

`SA2OptionDataGraphic.UpdateQuality` lines 257–299 give the following exact combinations. The display mode, resolution, brightness and frame limit are separate settings.

| Preset | Shadow | AO | Light | Level | Texture | Effects | Character |
| --- | --- | --- | --- | --- | --- | --- | --- |
| High | On | On | High | High | High | High | High |
| Medium | On | Off | Medium | Medium | Medium | Medium | Medium |
| Low | Off | Off | Low | Low | Low | Low | Medium |
| Lowest | Off | Off | Lowest | Lowest | Lowest | Lowest | Low |

The normal recommendation is native. When the benchmark fails and resolution is unset, lines 66–84 and 209–229 map compatibility levels 3, 2, 1 and 0 to High at 1920×1080, Medium at 1920×1080, Low at 1366×768 and Lowest at 1024×768. The script checks the display maximum. Prologue, Survival and WaveDefense have mode-specific command lists in exports 25112, 25192 and 25307.

The [separate controls](controls-evidence.md) include the two combined presets. `SA2OptionDataSystem` lines 464–478 apply a resolution ratio, sound style and field of view together. SA1 requests 4:3, sound style 1 and horizontal/vertical FOV parameters 85 and 80. SA2 requests 16:9, sound style 0 and the default camera. `Default__SA2GamePlayerCamera` at 16273 stores horizontal FOV 90. The script leaves the vertical default to the camera. `SA2OptionDataHandling` lines 43–77 preserve zoom and defer to the scenario camera when appropriate.

## Map environment

`environment.txt` contains one whitespace-separated row for each of the 16 map directories. The first field is the original directory name. The next 23 numbers are in this order.

```text
fogType fogStart fogDensity fogHeight fogFalloff fogMaxOpacity fogR fogG fogB
bloomScale bloomThreshold bloomR bloomG bloomB
focusDistance focusRadius farBlur toneScale farContrast farSharpen sunX sunY sunZ
```

Fog type 1 is HeightFog, type 2 is ExponentialHeightFog and 0 means no supported fog. Each density uses the original component's units. The two models use different scales. The fog color is LightColor for HeightFog and OppositeLightColor for exponential fog. The last three numbers form the unit vector toward the dominant directional light, or zero when none is present. Color channels are RGB bytes divided by 255.

The reader takes the enabled postprocessing volume with the largest world-space bounding box in the art environment sublevel. It reads the volume's settings with the serialized defaults in `Engine.u` export 20272. A disabled field override uses the persistent map's WorldInfo settings. Fog component defaults come from exports 13664 and 9647. Disabled bloom and depth of field use zero scale and zero far blur respectively. This table represents one environment per map. It omits local volume transitions, color grading textures and dynamic exposure.

For example, `Final_WareHouse_ArtEnv.umap` export 360 sets height fog at Z 1688.62, density 0.00015, start distance 2000 and RGB 161/173/199. Volume 622 supplies bloom scale 0.2 and tint 254/255/235, focus distance 1500, inner radius 1500, maximum far blur 0.7, tone scale 1.2 and far contrast/sharpen fractions 0.3 and 0.2.

## Body physics and timing

The [runtime rig](ragdoll-rig.md) uses a reduced skeleton. The source packages `PC_TP_Male_PhysicsAsset.upk` and `PC_TP_Female_PhysicsAsset.upk` contain 20 bodies with 19 constraints and 32 bodies with 31 constraints respectively. The extra female bodies include hair. The male asset has 16 capsules, five boxes and one sphere. The female asset has 27 capsules, five boxes and one sphere. Individual bodies can use several shapes.

All 20 male bodies and 23 female bodies refer to the physical material at male export 1. It specifies friction 2.3, restitution 0.45, density 3 and both linear and angular damping 1. The JSON includes the serialized shape transforms and constraint axes. Some fields are omitted when equal to inherited defaults. For example, the first male thigh constraint at export 71 limits swing to 50 and 35 degrees and twist to 30 degrees. The corresponding female values are 45, 20 and 25 degrees.

* `SA2FamilyInfo` export 38958 lines 392–482 consults the damage weight table, hit bone, shot direction, weapon, distance, movement, crouch state and synchronized random seed. Both third-person animation packages contain 53 clips named `D_*`. The `D_Head_B` clips at male export 2194 and female export 1853 have 46 samples over 1.5 seconds.
* `SA2Pawn` export 39304 lines 2953–3016 plays an available grounded death clip at rate 1 with 0.05 seconds of blend-in and root motion. An unsupported pawn or missing clip starts physics immediately. Animation end, wall contact or a failed floor check 15 units beneath the mesh can transfer control to physics, per lines 5330–5384 and 6497–6508.
* Lines 2672–2729 copy the current animated pose into rigid bodies and stop animations. A three-second timer checks motion, repeats while speed exceeds 3 and otherwise sets physics to None.
* Lines 2731–2838 use the normalized hit momentum and an impulse at the hit location. Weapon defaults at export 29204 include impulse 25, airborne scale 600 and velocity scale 35. The M4A1 archetype at export 127 of `SA2Weapon_M4A1.upk` sets the airborne scale to 300. Wall contact during the first 0.1 seconds of a death clip uses an impulse and velocity without airborne scaling. These serialized parameters do not define a complete native physics solver.
* The pawn default at export 4716 sets CorpseLifeSpan to five seconds. Lines 5600–5617 keep directed bomb-mode bodies until round cleanup. Lines 5568–5569 give a torn-off pawn hidden on a listen server a one-second lifetime.

## How the replacement client uses the settings

Open Options with O in the lobby or press Esc then O during a match. Apply saves to `build/sa2-settings.ini`, with an optional `SA2_SETTINGS` path override. A new display mode is provisional until confirmed. Escape or a 15-second timeout reverts it. The window starts at 1280×720, Medium, 62 FPS with no saved configuration. These defaults were chosen locally. `--max-graphics` selects High, native borderless and uncapped rendering for that launch. It does not write preferences at startup.

The display menu exposes the 12 fields in the table above. SDL display sizes extend the eight original choices. Fullscreen requires an available hardware mode. The borderless path scales the chosen render size to the desktop. Brightness previews a gamma curve from 1 to 3. The rendering paths approximate the unavailable engine buckets as follows.

| Control | Replacement rendering path |
| --- | --- |
| Dynamic shadows | Depth-tested contact shadows under live players and simulated bodies. Shadows in baked lighting remain visible. |
| Ambient occlusion | Eight directional depth samples in screen space before the view model and HUD. |
| Lighting | Baked atlas mip level, map-specific light direction, fog, tone and lighting calculations. |
| Level detail | Distance clipping for alpha-tested detail geometry. The structural mesh and server collision stay fixed. |
| Texture detail | Diffuse texture mip level and anisotropic filtering where available. |
| Effect detail | Depth of field, bloom, sharpening, light shaft intensity and muzzle flash detail. |
| Character detail | Character and weapon texture mip levels and animation interpolation. The converted mesh remains LOD0. |

The other pages support two saved profiles, 31 key or mouse assignments, click/hold, acceleration, inversion, sound previews, four independent [SA1 sound styles](legacy-audio.md), firing effects and HUD choices. The four crosshair choices use original SA2HUD_Crosshair image sequences starting at 7, 29, 50 and 71. The mapping of those sequences to buttons and the spread response are inferred. Enemy tint uses line of sight. The original [controls inventory](controls-evidence.md) also includes unavailable actions and service features. Community, clan and rank services, recording, complete teammate labels and every original command are still incomplete.

### Saved equipment

Equip a character for each team and choose a primary, sidearm and melee weapon in Inventory. The client saves each change and the last selected team immediately to `build/sa2-loadout.ini`. It restores them in the lobby and on `--quick` launches. The server still balances teams when you join. Apply the M4A1 sight choice in Options to save it in `build/sa2-settings.ini`. Keep both files when updating on Linux or Windows.

The flags `--character`, `--primary`, `--secondary` and `--melee` override individual choices for one launch. Demo and timed runs skip the equipment file. If an update is missing an equipped item, the client temporarily uses the stock item for that slot. With a custom `SA2_SETTINGS` path, the equipment file uses the same path with `.loadout` appended.

### Enemy identification

The supplied SA2GFxHUD_Crosshair and SA2GFxHUD_CustomAim ScriptText select a pawn before filtering teammates. The class defaults enable names out to 1,000,000 units. Automatic color affects the reticle independently of the enemy name. The HUD movie centers EnemyName below the crosshair. Colors are approximations. Native PickPawn internals remain unverified. The client tests the displayed skeleton using the server hit nodes, with a box fallback for old asset sets and baked melee poses.
