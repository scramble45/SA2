# Ground movement, jumps and falls

The server and client prediction run `World::move` in `server/shared.hpp` every 1/60 s. A pawn's position is the bottom center of its collision bounds. Distances are in Unreal units. All movement state used for prediction already travels in an SA2R4 snapshot. The server separately tracks the floor height for damage in `Fighter::lastFloorZ`.

## Source data

The [script inspection tool](scripts.md) can display the following excerpts directly from the supplied build.

```sh
python3 tools/scripts.py --class SA2PlayerInput --lines 85:102
python3 tools/scripts.py --class SA2PlayerController --lines 931:958
python3 tools/scripts.py --class SA2Pawn --lines 3461:3528
python3 tools/scripts.py --class SA2Pawn --lines 5184:5206
python3 tools/scripts.py --class SA2Pawn --lines 4106:4144
python3 tools/scripts.py --class SA2TeamGame --lines 309:330
python3 tools/scripts.py work/SuddenAttack2/SA2Game/Script/Engine.u --class Pawn --lines 153:168
python3 tools/scripts.py work/SuddenAttack2/SA2Game/Script/Engine.u --class Pawn --lines 1305:1310
python3 tools/scripts.py work/SuddenAttack2/SA2Game/Script/Engine.u --class LadderVolume --lines 94:114
```

* `SA2Game.u` export 4716, `Default__SA2Pawn`, gives ground speed 330, acceleration 3000, crouch ratio 0.43, step height 28, JumpZ 566, SuperJumpZ 10 and AirControl 0. The collision radius is 24, the standing height is 128 and the crouched height is 108.
* The client uses the 116 ms request window in `SA2PlayerController` lines 937–952. It latches a key, mouse or wheel press across render frames and consumes it once on the floor, on a ladder or immediately after walking off a ledge. Pausing, opening chat or dying clears the request.
* `SA2PlayerController.CheckJumpOrDuck` processes jump before the crouch request and only changes crouch outside falling physics. A standing player pressing crouch and jump together takes a normal jump. A previously crouched player keeps the crouched bounds through the jump. Standing again requires head clearance.
* `SA2Pawn.DoJump` computes crouched takeoff speed as `sqrt(JumpZ² - 2 × SuperJumpZ × GravityZ)`. This adds 10 units of height. The vertical integrator uses the average of the tick's starting and ending speeds. At the estimated gravity of −1500, unobstructed jumps peak about 107 and 117 units above takeoff respectively.
* `Engine.u` export 8309 gives the default physics volume terminal speed of 4000. `SA2Game.u` export 12959 gives 1500 for the water volume. The pawn's MaxFallSpeed of 2000 is a landing threshold. `SA2Pawn.TakeFallingDamage` uses it in sound selection at lines 5230–5236.

## Ground velocity

`SA2PlayerInput` lines 85–102 give forward movement priority over backward movement when three or four directional keys are held. Left and right cancel one another. Holding only forward and backward still cancels both.

The server and prediction use [UE3 build 10897 walking physics](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Development/Src/Engine/Src/UnPhysic.cpp#L1273-L1510) for dry ground without root motion. Engine.u export 8309 gives GroundFriction 5. At 60 Hz the entire tick fits in one braking step. Releasing input retains 5/6 of horizontal speed each tick until speed falls below 10. From 330 the pawn stops on tick 20. With input, velocity turns 1/12 toward the requested direction at the existing speed before acceleration. Walk and crouch scale both thrust and the final speed limit. Crouch takes priority.

[UE3 StartFalling](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Development/Src/Engine/Src/UnPhysic.cpp#L1231-L1268) starts a fall with zero vertical velocity and passes any unused movement time to falling physics. Our fixed-step solver treats a walking step off a ledge as a completed tick. `SA2Pawn.DoJump` permits a jump while falling with zero vertical velocity, giving one tick to jump off the edge before gravity takes effect. A ceiling hit can also reset vertical velocity, so we check headroom before accepting the jump.

## Ladders and terminal speed

`Pawn.CanGrabLadder` and `LadderVolume.PawnEnteredVolume` allow uncrouched players to catch a ladder during a jump or fall. We check the approach against the ladder direction using horizontal velocity or movement input. A dot product above 0.1 qualifies. The path to the rungs must be clear and the player must not be moving away, so a jump off the ladder stays detached.

SA2Pawn export 4716 sets LadderSpeed to 300. SA2Pawn lines 1000–1012 delegate climbing to the base pawn. [UE3 physLadder](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Development/Src/Engine/Src/UnPhysic.cpp#L2945-L3014) uses the sign of the input projection for full-speed ascent or descent. None of the nine LD volumes enables ladder strafing. Releasing movement holds the current rung. Once attached, jumping sets horizontal velocity away from the ladder at 300 with no upward impulse (SA2Pawn lines 3487–3489). Our foot and lip paths still approximate brush contact.

[UE3 physFalling](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Development/Src/Engine/Src/UnPhysic.cpp#L2265-L2281) limits the magnitude of the three-dimensional velocity after displacement. This reduces lateral speed during a terminal fall.

## Collision

The walking sweep uses axis-aligned collision bounds, consistent with Epic's description of PHYS_Walking and nonzero-extent tests. [UE3 Collision Technical Guide](https://docs.unrealengine.com/udk/Three/CollisionTechnicalGuide.html)

Each horizontal sweep finds the first blocking box and moves to contact, removing the velocity into the wall while retaining tangent motion. A grounded pawn may clear overlapping stair pieces by raising its bounds up to 28 units and checking headroom over the entire step. An ascending jump that touches a reachable lip retains its takeoff velocity while the feet rise. The sweep still blocks displacement through the side. A taller wall stops normal velocity immediately. This is a compatibility fix inferred from close jumps in the maps. Shallow descents maintain ground contact. Steeper drops enter falling physics. The vertical pass chooses the closest ceiling or highest supporting floor.

Gravity and the walking speed of 180 remain estimates because the supplied build lacks the original configuration. We assume full directional input before applying the engine acceleration cap. The controller calls native `SA2Pawn.GetSA1MoveAccel`, whose implementation is absent from the scripts. Separate horizontal and vertical passes, collision boxes and the absence of moving platforms, player stacking and swimming limit parity with the original engine.

## Falling damage

`SA2Pawn.TakeFallingDamage` measures from the last grounded position to the landing, excluding the jump's upward travel. At a drop of 310 or more, the server converts `5 + 195 × (distance - 310) / 490` to integer damage. A fall of 548 leaves a full-health player at 1 HP. At 549, it kills. `Engine.Pawn.ChangeHealth` lines 2331–2342 preserve health during spawn protection.

The source excludes ladders and touching water. Climbing updates the departure height at each rung. `Umap/StormVill/Final_StormVill_LD.umap` export 434 and its brush component 211 give the only SA2WaterVolume found in the 13 arenas. Its eight world-space corners bound (−3027, 195, 56) to (−2808, 983, 136). The shared loader applies that measured box only to StormVill, preserving existing map files. Water-like surface materials alone have no effect on damage.

`Archetypes/AT_Original/DamageTypes/SA2DamageType.upk` export 7 marks SA2DmgType_Fell as world damage and disables armor absorption and blood decals. `SA2Pawn.TakeDamage` clears the last attacker for falls. `SA2Game.ScoreKill` lines 428–445 and `SA2TeamGame.ScoreKill` lines 309–330 award no points for these deaths. The server uses the regular death counter and respawn timer, with no weapon hit or kill event. Clients see health and death in their usual snapshots. A distinct fall entry in the kill feed and damage-specific movement penalties remain unavailable.

## Verification

Run these from the project root with the existing map data.

```sh
for test in movement routes map_routes ladders ledge_jumps running_jumps simulation loadout lobby; do
    g++ -std=c++17 -O2 -Wall -Wextra -Iserver "tests/$test.cpp" -o "/tmp/sa2-$test" &&
        "/tmp/sa2-$test" || exit 1
done
```

The ledge audit in `tests/ledge_jumps.cpp` looks up to 40 units from walking waypoints in four directions. It tests a standing or crouched jump from rest against the face of each low obstacle with clear headroom and room to land. It checks actual ground contact and height. This samples accessible edges, excluding narrow approaches, diagonal jumps, gaps, and geometry absent from the collision data.

The movement test checks all 16 directional combinations, jump height and timing, stance changes, wall sliding, step clearance, landing damage, armor, spawn protection, bot deaths, attacker credit, ladder and water exclusions, respawn, and replay from serialized snapshots. The route checks passed all 128 Warehouse and 1,530 additional-map traversals, with a maximum of 2,183 ticks on the additional maps. All nine ladders passed walking, running jump, falling grab, crouch and jump-off checks.

## Uncapped rendering

The camera interpolates between the last two local prediction ticks. Mouse look uses the current frame. Each authoritative correction replays pending movement using the same camera history. A respawn or a position change exceeding 90 units resets interpolation. For another player, the client evaluates position, pitch and shortest-path yaw as a function of elapsed time since the server snapshot, then advances the equip and reload timers. This keeps the path independent of the number of render frames. There is up to one tick of local camera delay. No interpolated positions are used to calculate server hits.

The supplied SA2Pawn.TakeFallingDamage and SA2CameraOffsetMgr.WaveFn_SlowOff scripts drive the hard landing response. Pitch rises five degrees with a random five-degree roll to either side over 50 ms and returns over 150 ms. Input includes the pitch offset while the mouse baseline stays unchanged. The server estimates impact speed from gravity and velocity before the movement step clears vertical speed. Speeds above 1,000 and 2,000 units per second select local and spatial fall voices respectively. Death triggers the character voice before the delayed body impact.
