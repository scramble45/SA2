# Rifle and pistol effects

Run `python3 tools/weapon_fx.py` after extracting the game and `python3 tests/test_weapon_fx.py` to compare the effect graph, muzzle light and texture bindings against the local packages. The nine sheets and the WF01 table go in `build/assets/weapon-fx`. Older packs without the table retain the procedural flash and casing.

In Weapon_FX_01, exports 21550 and 21551 are the shared M4A1 and AK47 first-person and third-person flashes. Exports 21557 and 21558 are the corresponding pistol effects. Exports 21566–21569 supply the four ejection systems. The first LOD's enabled sprite layers refer to nine textures through the material graph. The converter samples eight repeatable variations of each burst, including lifetime, location, velocity, acceleration, spin, size, color, opacity and SubUV frame. The renderer keeps births for a second per shooter, so firing again can leave earlier casings and smoke visible.

The LOD0 M4A1 barrel socket is export 47. The upper receiver supplies the eject and flash-light sockets at 85 and 89. USP45 exports 4–6 supply all three.

The AK47 archetypes at exports 134 and 136 reference the same rifle flash and shell systems as the M4A1. Their attachment points differ. In `AR_AK47_Barrel_00`, export 45 places the muzzle at (52.277901, 0, 3.5). In `AR_AK47_Upper_00`, export 62 places the eject socket at (10.502032, 1.055205, 5.999999) and export 66 supplies the light position. These are the base 000 LOD0 meshes. The converter appends these positions to WF01. Clients use the same values internally when reading the earlier table.
Each gun has a two-key light override at 0 and 0.1 seconds. The first-person renderer interpolates it on the arms and gun at high lighting and effect settings. The flash and casing switches are independent.

Mesh emitters and scene distortion remain absent. The camera-facing sprite shader approximates material response in a display-space framebuffer. Bursts use the current weapon transform, so older smoke and casings can follow a moving gun. The rifle light uses the World_Dummy socket coordinates in weapon space. For third-person rifles, the converter samples WeaponPoint from W_Fire_AR and W_Sit_Fire_AR at 30 Hz. The rifle, flash and shell emitter share its rotation and translation over the current movement pose. Older packs without soldier.socket retain the previous vertex-based fallback. The pistol still estimates flash movement from the nearest barrel vertex. The timing starts on local receipt of an acknowledged shot. Each new shot serial creates a separate visual burst. If several snapshots arrive before a frame, the client uses their tick spacing to age earlier bursts. For serials skipped within a single update it estimates spacing from weapon cadence. Gunshot audio uses the same tick and cadence estimates when several shots arrive together. Earlier clips start at the elapsed sample, including impact and distant echo delays. First-person recoil still restarts on the newest shot.

`make check-render` captures both viewpoints and each gun at 12, 90 and 180 ms after firing. Inspect `build/captures/burst-*.ppm`.

## G400 explosion

The grenade projectile uses the impact table in `ImpactInfos.upk`. Its default explosion reference at import −68 points to `Weapon_FX_01` export 21517. Run `python3 tools/weapon_fx.py` to convert the nine enabled sprite emitters into eight deterministic variations. Each variation has 20 births, including delayed dust, lens flares and smoke. The fireball and rolling smoke use 8×4 atlases from `Env_FX_01` exports 2888 and 2908 with blending between successive frames. A client with the previous effects pack can still load its existing firearm tables.

Export 6 of `ImpactInfos.upk` selects a separate Cascade system for each of the following materials. The runtime uses the nearest mapped floor within 24 units and falls back to stone for unmapped surfaces and older effect packs. The render test captures all six effects at 240 ms in the same scene.

| Surface | Weapon_FX_01 export | Sprites per burst |
| --- | ---: | ---: |
| Stone | 21517 | 20 |
| Clay | 21514 | 30 |
| Metal | 21519 | 26 |
| Wood | 21522 | 36 |
| Water | 21521 | 42 |
| Stagnant water | 21520 | 34 |

The renderer places each burst at the server's detonation point. It assumes a floor normal because the current G4 event has no surface normal. Mesh debris, distortion, projected decals and explosion lighting are still missing. Sprite shading and initial placement approximate the original material graphs and primitive distributions.

`SA2Proj_GrenadeBase.ShakeWorld` requests 0.28 seconds of local camera movement. The default object supplies radii of 700 and 800 units. `SA2PlayerController` lines 2169–2225 provide a random offset of up to 4.8 units on each axis with linear falloff over those last 100 units. The replacement samples at 60 Hz, independently of display refresh and without modifying the aim sent to the server.

`make check-render` saves six stages as `build/captures/g400-blast-*.ppm` and checks that the scene returns to its original pixels after expiry.
