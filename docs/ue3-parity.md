# Aftershock Engine compatibility with UE3

We use [UE3 build 10897](https://github.com/CodeRedModding/UnrealEngine3/tree/601d6a1f50a0a4a67e3ee0c352333783408d1ba7) as a native implementation reference. Check the supplied SA2 classes and map overrides before applying stock engine defaults. The [lighting comparison](lighting.md#lighting-moving-meshes) records the first verified matches and differences.

The Linux and Windows clients use C++17, SDL2 and OpenGL. The server runs a separate authoritative simulation. The supplied game's scripts, packages and measured outputs are the primary reference for SA2. Epic describes native C++ source access separately from UDK distribution in the [UDK FAQ](https://docs.unrealengine.com/udk/Three/DevelopmentKitFAQ.html). Engine documentation describes intended behavior. Matching a documented feature alone does not establish an exact match to this build.

## What the tests cover

| System | Implemented and checked | Important gaps |
| --- | --- | --- |
| [Server](protocol.md) | Room directory, teams, late join, rematches, firing, hit events and input acknowledgements. The simulation runs at 60 Hz and publishes snapshots at 20 Hz. | Replacement SA2R4 messages, one team match rule set, simplified bots. The original service protocol, progression, other modes and full match rules remain outside this server. |
| [Movement](movement.md) | Prediction and replay, UE3 ground steering and braking, continuous wall sweeps, steps, crouch jumps, falling damage and nine ladder paths. Tests traverse 1,658 spawn routes across 13 PvP levels. | Simplified collision boxes, estimated gravity and walking speed. No full rigid-body interaction, swimming or platform behavior. |
| [Combat](loadout.md) | M4A1, AK47, M16, MP5, TRG21, USP45, Magnum and Gurkha with separate fire modes, stance and burst spread, reload timing, 23 animated hit nodes per skeleton, armor and reticle frames. G400 throws include enemy contact, bounces, blast cover and damage. | Other weapons, attachments, mixed and transparent cover, hit alignment during recoil and corpse collision and random sequence matching. |
| [Poses](locomotion.md) | 18 character families, 176 movement and stance clips per family, plus 14 draw and reload clips, 10 grenade actions, 8 SMG, 12 sniper actions and 60 radio gestures. Separate player state, vertical aim, jumping and authored hair chains where available. | Blending, hand placement, weapon part animation and turn-in-place behavior are partial. |
| [Ragdolls](ragdoll-rig.md) | 18-joint physics, hit position, inherited motion, wall and floor sweeps, fixed 120 Hz stepping tested across seven render rates. | Simplified constraints, shapes and death selection. No exact PhysX comparison. |
| [Lighting](lighting.md) | Static atlases, per-pixel SH indirect light on High and Medium, two directional lobes on lower presets, shadowed sunlight for actors, height fog and floating-point scene color with filmic tone mapping. All 202 PvP spawn positions have sample coverage and both team views are rendered on all 13 maps. | Approximate gamma, light response, contact shadows, materials and post-processing. No full linear-light pipeline or dynamic shadow maps. |
| [Effects](particles.md) | Active fire, smoke and ash in 14 of 16 level tables, plus 22 local fire lights with matched receiver geometry. [Firearms](weapon-fx.md) have separate first-person and third-person bursts. | Scripted triggers, dynamic attachment motion, distortion, collision and some material operations. |
| [Maps](map-art.md) | 13 multiplayer maps plus Lobby, First_5min and WaveDefence scene data. The Salvatore helicopter uses the map's flight animation. | The latter two scenes do not implement their original tutorial or defense rules. Not every moving object, trigger or Kismet event has been recovered. |
| [Menus](menu.md) and [sound](audio.md) | Extracted UI art, key bindings, graphics options, inventory views, character selection, positional audio, [surface sounds](surfaces.md) and callouts. | Full Scaleform behavior, localization, all cues and mixing, original online services and every option have not been verified. |

## Engine references

* Epic's [networking overview](https://docs.unrealengine.com/udk/Three/NetworkingOverview.html) describes server authority. The [collision technical guide](https://docs.unrealengine.com/udk/Three/CollisionTechnicalGuide.html) and [physics overview](https://docs.unrealengine.com/udk/Three/PhysicsHome.html) distinguish pawn movement and rigid-body simulation.
* The [AnimTree guide](https://docs.unrealengine.com/udk/Three/AnimTreeEditorUserGuide.html) describes the animation graph. See the local pose notes for exact SA2 exports and reconstructed branch selection.
* [Lightmass](https://docs.unrealengine.com/udk/Three/Lightmass.html), [post-processing](https://docs.unrealengine.com/udk/Three/PostProcessEffectsHome.html) and the [particle system reference](https://docs.unrealengine.com/udk/Three/ParticleSystemReference.html) describe the inputs used by the renderer.

## Reproduce the checks

Run from a local checkout with the [supplied game content extracted](archives.md). The private assets stay on the machine. Rebuild the data first when changing converters. Render tests use software OpenGL on an isolated X display. Set `PROTON_DIR` to a Proton installation if the default GE-Proton path is unavailable.

```sh
make data
make check
make check-render
make check-hosting
python3 tests/capacity.py --grenades --seconds 25 --maps 11 12
bash tools/build_clients.sh
bash tests/grenade.sh
bash tests/grenade.sh --proton
bash tests/client_release.sh
bash tests/gameplay_release.sh
```

The last two commands cover different failures. The first starts both extracted clients without assets, checks the rendered test frame, reads the server settings and exercises TLS. The second runs both with assets against a local server, checks shots, ammo and a rendered gameplay frame, and saves logs and screenshots under `work/gameplay-release.*`. Native Windows hardware and the original retail runtime still need independent comparison.
