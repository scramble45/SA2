# Rifle and pistol effects

Run `python3 tools/weapon_fx.py` after extracting the game and `python3 tests/test_weapon_fx.py` to compare the effect graph, muzzle light and texture bindings against the local packages. The nine sheets and the WF01 table go in `build/assets/weapon-fx`. Older packs without the table retain the procedural flash and casing.

In Weapon_FX_01, exports 21550 and 21551 are the shared M4A1 and AK47 first-person and third-person flashes. Exports 21557 and 21558 are the corresponding pistol effects. Exports 21566–21569 supply the four ejection systems. The first LOD's enabled sprite layers refer to nine textures through the material graph. The converter samples eight repeatable variations of each burst, including lifetime, location, velocity, acceleration, spin, size, color, opacity and SubUV frame. The renderer keeps births for a second per shooter, so firing again can leave earlier casings and smoke visible.

The LOD0 M4A1 barrel socket is export 47. The upper receiver supplies the eject and flash-light sockets at 85 and 89. USP45 exports 4–6 supply all three.

The AK47 archetypes at exports 134 and 136 reference the same rifle flash and shell systems as the M4A1. Their attachment points differ. In `AR_AK47_Barrel_00`, export 45 places the muzzle at (52.277901, 0, 3.5). In `AR_AK47_Upper_00`, export 62 places the eject socket at (10.502032, 1.055205, 5.999999) and export 66 supplies the light position. These are the base 000 LOD0 meshes. The converter appends these positions to WF01. Clients use the same values internally when reading the earlier table.
Each gun has a two-key light override at 0 and 0.1 seconds. The first-person renderer interpolates it on the arms and gun at high lighting and effect settings. The flash and casing switches are independent.

Mesh emitters and scene distortion remain absent. The camera-facing sprite shader approximates material response in a display-space framebuffer. Bursts use the current weapon transform, so older smoke and casings can follow a moving gun. The rifle light uses the World_Dummy socket coordinates in weapon space. For third-person rifles, the converter samples WeaponPoint from W_Fire_AR and W_Sit_Fire_AR at 30 Hz. The rifle, flash and shell emitter share its rotation and translation over the current movement pose. Older packs without soldier.socket retain the previous vertex-based fallback. The pistol still estimates flash movement from the nearest barrel vertex. The timing starts on local receipt of an acknowledged shot. Multiple shots arriving in a single snapshot still create one burst.

`make check-render` captures both viewpoints and each gun at 12, 90 and 180 ms after firing. Inspect `build/captures/burst-*.ppm`.
