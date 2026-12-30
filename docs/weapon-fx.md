# Rifle and pistol effects

Run `python3 tools/weapon_fx.py` with the local game data available and `python3 tests/test_weapon_fx.py` to compare the effect graph, muzzle light and texture bindings against the local packages. The nine sheets and the WF01 table go in `build/assets/weapon-fx`. Older packs without the table retain the procedural flash and casing.

In Weapon_FX_01, exports 21550 and 21551 are the shared M4A1 and AK47 first-person and third-person flashes. Exports 21557 and 21558 are the USP45 first-person and third-person effects. The B93R uses 21557 locally and 21560 remotely. The Desert Eagle, Anaconda and Magnum use 21560 in both views. Its flash lasts 80 ms with 500 ms of smoke. The optional PistolBig section extends WF01, preserving the older table as a byte-for-byte prefix. Clients without that section fall back to the USP45 flashes. Exports 21566–21569 supply the four ejection systems. The first LOD's enabled sprite layers refer to nine textures through the material graph. The converter samples eight repeatable variations of each burst, including lifetime, location, velocity, acceleration, spin, size, color, opacity and SubUV frame. The renderer keeps births for a second per shooter, so firing again can leave earlier casings and smoke visible.

The LOD0 M4A1 barrel socket is export 47. The upper receiver supplies the eject and flash-light sockets at 85 and 89. USP45 exports 4–6 supply all three.

The AK47 archetypes at exports 134 and 136 reference the same rifle flash and shell systems as the M4A1. Their attachment points differ. In `AR_AK47_Barrel_00`, export 45 places the muzzle at (52.277901, 0, 3.5). In `AR_AK47_Upper_00`, export 62 places the eject socket at (10.502032, 1.055205, 5.999999) and export 66 supplies the light position. These are the base 000 LOD0 meshes. The converter appends these positions to WF01. Clients use the same values internally when reading the earlier table.
Each gun has a two-key light override at 0 and 0.1 seconds. The first-person renderer interpolates it on the arms and gun at high lighting and effect settings. The flash and casing switches are independent.

Mesh emitters and scene distortion remain absent. The camera-facing sprite shader approximates material response in a display-space framebuffer. Bursts use the current weapon transform, so older smoke and casings can follow a moving gun. The rifle light uses the World_Dummy socket coordinates in weapon space. For third-person rifles, the converter samples WeaponPoint from W_Fire_AR and W_Sit_Fire_AR at 30 Hz. The rifle, flash and shell emitter share its rotation and translation over the current movement pose. Older packs without soldier.socket retain the previous vertex-based fallback. All five pistols share the original WeaponPoint motion stored under `assets/firing/USP45`. Each character has 11 standing and 11 crouching samples. Rotation and translation relative to the first sample move the weapon, muzzle flash and shell emitter together. Older packs without these files still use the nearest barrel vertex. The timing starts on local receipt of an acknowledged shot. Each new shot serial creates a separate visual burst. If several snapshots arrive before a frame, the client uses their tick spacing to age earlier bursts. For serials skipped within a single update it estimates spacing from weapon cadence. Gunshot audio uses the same tick and cadence estimates when several shots arrive together. Earlier clips start at the elapsed sample, including impact and distant echo delays. First-person recoil still restarts on the newest shot.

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

The table above describes the nearest detail level. The client selects one of three particle sets using the distance from the local pawn’s eye at detonation. The source `LODDistances` thresholds in Unreal units are 2,000 and 4,000 for stone, 1,800 and 3,000 for clay and metal, 1,500 and 3,000 for wood and water, and 1,500 and 2,500 for stagnant water. Older packs without `g400-lods.txt` retain the nearest set. Freezing that choice during the burst is an approximation. Distant emitters have their own sprite counts, timing and curves. Mesh counts use the corresponding subset of the near variants. At the farthest distance, the water ring lasts 0.3 seconds and stagnant water drops one spray plane.

The renderer places each burst at the server's detonation point. The G4 event has no surface normal. The client traces along six axes for the nearest opaque face within ten units and rotates local X toward its normal. It uses an upward normal for water or an airborne explosion. Sprite shading and initial placement approximate the original material graphs and primitive distributions.

The two highest effect settings also spawn 5–7 mesh fragments for stone, wood, clay and stagnant water. The exporter uses emitters 21171, 21231, 21128 and 21201, LOD0 meshes 22397 and 22400, and textures 22508 and 22509. Each piece follows its sampled launch direction, acceleration and spin. Stone uses the squared texture color from the original emissive material. Wood lighting is approximate. Clay disables collision. These cosmetic pieces have no effect on player health.

The client sweeps each fragment center against the opaque map triangles at 60 Hz. It splits a flight at the top of an arc to catch thin ceilings and solves for the time the fragment reaches the contacted plane. Velocity and spin change at impact using the original per-axis damping. The rebound consumes the remaining tick time and can hit another surface before the tick ends. Draws between ticks follow the same trajectory. The trace tests the center, so the outer edges of a rotating fragment can still clip geometry.

A separate translucent mesh layer uses Env_FX_01 exports 2762 and 2909. Stone and stagnant water spawn one or two pieces, wood spawns two and metal spawns five or six across two emitters. These layers follow their launch and gravity curves without collision. The client sorts pieces by view depth within each burst. Random sampling uses eight baked variants.

Metal also uses ribbon emitter 21185, which follows source 21189 named `SA2`. At the two higher effect settings, four to six sparks start in a 30-unit sphere centered 50 units along the surface normal. Each spark leaves a point every 30 units and at each impact so the ribbon follows the rebound. Lifetime, width, tint and opacity come from the original distributions. The shader uses the three source textures, world-space noise and ramp. Each trail shares a sampled lifetime and starting width across its points. Collision uses the same fixed-step center trace as fragments. The [debris tests](../tests/fractures.cpp) compare the same launch at 30 to 1,000 Hz and check thin surfaces, gravity, spin and two contacts in one tick. The stone smoke beam remains unresolved because its LOD is enabled but the required module has `bEnabled=False`.

Water and stagnant water use three local-space mesh emitters each at the two higher effect settings. The 144-triangle splash ring uses separate color and opacity sheets. It lasts 0.2 seconds on water and starts 0.1 seconds into the stagnant-water burst for 0.4 seconds. Two crossed spray planes last 1.2 and 1.3 seconds. Engine.u export 18959 supplies the inherited unit scale. The moving layer uses the original local acceleration of −400 or −500. Opacity, translucent draw order and 13-key curve interpolation approximate UE3. Run `python3 tools/weapon_fx.py` to regenerate the table and three textures.

`SA2Proj_GrenadeBase.ShakeWorld` requests 0.28 seconds of local camera movement. The default object supplies radii of 700 and 800 units. `SA2PlayerController` lines 2169–2225 provide a random offset of up to 4.8 units on each axis with linear falloff over those last 100 units. The replacement samples at 60 Hz, independently of display refresh and without modifying the aim sent to the server.

`make check-render` saves six stages as `build/captures/g400-blast-*.ppm` and checks that the scene returns to its original pixels after expiry.

## Blast marks and light

`ImpactInfos.upk` export 6 references `MITV_Grenade_Decal_01`. The exporter reads its parent material's 512×512 texture from `Weapon_FX_01` export 22468. It stores the complement of the texture plus the material's 0.06 bias for multiplicative blending. The client projects a 300×300 mark to depth 10. It follows `SA2Proj_GrenadeBase.CreateSideDecals` with four 150-unit traces from ten units above the primary face, depth 15 and a squared distance adjustment. Water and stagnant water skip the mark. The seven-second Fade curve starts after three seconds and holds full strength until 5.1 seconds. The original manager's separate decal lifetime limit is unknown. The client keeps up to 160 projections and removes them after ten seconds. Marks use opaque level triangles, independent of blood effects.

`SA2Weapon_G400.upk` exports 41 and 35 supply the two light keys. Over 0.2 seconds the radius changes from 800 to 600, brightness from 8 to 4 and the blue channel from 255 to 226. The light sits 200 units along the estimated normal, or halfway to an obstruction along that trace. The level shader handles up to 16 simultaneous flashes on opaque and cutout geometry when flash is enabled and lighting and effects are set to either of the two highest quality levels. The squared falloff follows `Engine.u` export 8584. Gamma conversion remains approximate.

`UDKBase.u` export 325 sets the weapon and character channels and disables shadow casting. The trace above positions the light. It does not cast a shadow from each intervening wall. Nearby characters, ragdolls, weapons and projectiles receive the four strongest concurrent flashes, leaving separate light slots for the sun and muzzle. The client samples attenuation at one point per model and computes facing at vertices or, for faces and eyes, per pixel. First-person light positions use the player's aim axes and compensate for left-handed view models. The four-light limit and actor sampling are renderer approximations.

The renderer checks wall and floor projection, water exclusion, fading with blood disabled and the return to baseline lighting. Inspect `build/captures/g400-scorch-*.ppm` and `build/captures/g400-light-*.ppm`.

## Firearm bullet holes

Run `python3 tools/bullet_decals.py` with the local game data available. ImpactInfos exports 2 and 9 specify the same 29 constant material instances in Weapon_FX_01. The projector uses the authored square widths of 7 units for metal, 8 for wood, clay, fabric, rubber and plastic, 9 for stone and 30 for glass. Water, snow and ice have no bullet decal. Glass uses the red channel for opacity and rubber modulates the existing surface. Material brightness and masked edges approximate the original shaders.

SA2WeaponAttachment.PlayImpactEffects uses a squared range of 16,000,000 and clamps grazing projections at a normal dot product of 0.7. The client uses the server's shot travel distance and the local rendered triangle to orient the mark. A plane check limits bleed through walls. The renderer retains at most 256 marks for 30 seconds and clears them between rounds. These limits are local estimates. The original DecalManager global lifetime was unavailable. DurationOfDecal only sets a dissolve start for time-varying instances, which these 29 are not.

### Gurkha wall contacts

Run `python3 tools/callouts.py` and `python3 tools/bullet_decals.py` to refresh the assets. ImpactInfo_NF (export 8) supplies 36 sound variants across 11 pools. Water shares the stagnant water pool. Knife contacts play immediately with positional attenuation. Stone and plastic share a scratch, as do clay, rubber and fabric. Metal and wood each have a distinct texture and glass selects among three instances. All marks use 24 × 5 units. The Gurkha attachment specifies 175° and 45° for successive slashes and −45° for a heavy attack. The local left-hand setting mirrors the player's own marks. Old packs without knife files still load. Shading and the receiver mesh remain approximations.
