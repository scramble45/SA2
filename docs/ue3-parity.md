# Aftershock Engine compatibility with UE3

We use [UE3 build 10897](https://github.com/CodeRedModding/UnrealEngine3/tree/601d6a1f50a0a4a67e3ee0c352333783408d1ba7) as a native implementation reference. Check the supplied SA2 classes and map overrides before applying stock engine defaults. The [lighting comparison](lighting.md#lighting-moving-meshes) records the first verified matches and differences.

The Linux and Windows clients use C++17, SDL2 and OpenGL. The server runs a separate authoritative simulation. The supplied game's scripts, packages and measured outputs are the primary reference for SA2. Epic describes native C++ source access separately from UDK distribution in the [UDK FAQ](https://docs.unrealengine.com/udk/Three/DevelopmentKitFAQ.html). Engine documentation describes intended behavior. Matching a documented feature alone does not establish an exact match to this build.

## What the tests cover

| System | Implemented and checked | Important gaps |
| --- | --- | --- |
| [Server](protocol.md) | Team Deathmatch on 13 maps, Bomb Mission on seven with sites enabled, room rotation and rematches. The simulation runs at 60 Hz with 20 snapshots per second. | SA2R4 is a replacement protocol. Bots and round rules are simplified. Four of the seven bomb maps are inferred from site volumes. Accounts and progression are separate service gaps. |
| [Movement](movement.md) | Prediction and replay, UE3 ground steering and braking, continuous wall sweeps, steps, crouch jumps, falling damage and nine ladder paths. Tests traverse 1,658 spawn routes across 13 PvP levels. | Simplified collision boxes, estimated gravity and walking speed. No full rigid-body interaction, swimming or platform behavior. |
| [Combat](loadout.md) | Both teams tested with 17 primaries, five pistols, eight attacks across four blades and G400. Firearms can use up to 200 ms of server history for 23 animated hit nodes. Sniper rounds can hit multiple aligned enemies. | Most cover uses boxes. Mixed and transparent surfaces, attachments, recoil alignment and the original random sequences still need comparison. |
| [Poses](locomotion.md) | 18 characters with 176 movement and stance clips each, plus weapon actions and radio gestures. Aim, spine and head inertia, authored chest motion and two [simulated hairstyles](dynamics.md) are active. | Hand placement, turn-in-place, clip transitions, weapon parts and hair contacts are incomplete. The presence of an animation track alone does not establish identical runtime blending. |
| [Ragdolls](ragdoll-rig.md) | 18 joints at 120 Hz, impact location, floor and wall sweeps. Recent third-person poses transfer limb velocity into falls. Standing headshots can play the original death clip. | Simplified shapes, constraints and death selection. The first-person player lacks a visible third-person pose to inherit. No exact PhysX comparison. |
| [Lighting](lighting.md) | Baked lightmaps, indirect light probes, local lights, height fog, tone mapping, lens reflections and [water reflections](../client/water.hpp). Both team views are rendered on all 13 maps. | Gun glass samples static captures. Water can reflect visible scene geometry on higher settings. Material response, dynamic shadows and post-processing differ from the original. |
| [Effects](particles.md) | Active fire, smoke and ash in 14 of 16 level tables, plus 22 local fire lights with matched receiver geometry. [Firearms](weapon-fx.md) have separate first-person and third-person bursts. | Scripted triggers, dynamic attachment motion, distortion, collision and some material operations. |
| [Maps](map-art.md) | 13 multiplayer maps plus Lobby, First_5min and WaveDefence scene data. The Salvatore helicopter uses the map's flight animation. | The latter two scenes do not implement their original tutorial or defense rules. Not every moving object, trigger or Kismet event has been recovered. |
| [Menus](menu.md) and [sound](audio.md) | Extracted UI art, key bindings, graphics options, inventory views, character selection, positional audio, [surface sounds](surfaces.md) and callouts. | Full Scaleform behavior, localization, all cues and mixing, original online services and every option have not been verified. |

## How to measure the remaining differences

* **Body physics.** Check the same turn, landing, mid-stride hit and fall against a wall on each skeleton. Compare joint angles, foot sliding, contact positions and settling time. UE3's [physics asset code](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Development/Src/Engine/Src/UnPhysAsset.cpp#L1869-L1904) applies rotational inertia to rigid bodies. Aftershock uses weighted points and distance constraints. Matching the starting pose leaves joint twist, angular limits and contact response to verify.
* **Shot paths and movement.** Test a shot through a visible gap separately from walking or jumping past it. The [cover converter](../tools/penetration.py) replaces 302 collision boxes with 75,839 triangles for selected Cross Counter shot paths. The other 12 maps still use box tests. The [running jump test](map-collision.md) covers 647,565 approaches, including repeated landings. It cannot establish that every accessible ledge matches the original.
* **Rendering and presentation.** Compare fixed cameras at matched field of view, exposure and time of day. Include a player crossing sunlight, a moving reflection, hair against a bright sky and smoke over water. Compare the start and end of each menu transition and sound cue against a recording of the same event.

The tests below measure Aftershock against its own behavior and the supplied asset data. An original gameplay capture with a known map, viewpoint and input sequence provides a stronger comparison. Any missing measurements should remain open.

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
