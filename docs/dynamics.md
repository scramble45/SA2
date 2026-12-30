# Character motion in the lobby and matches

The full-body clips contain the original secondary motion. The client also estimates how two loose hairstyles respond to turning a character in the preview or in a match. The [movement sampler](locomotion.md) keeps each player's response separate, even for players using the same character.

## Build and inspect

Use the [extracted game](archives.md) and original character mesh archive. These commands run from the repository root.

```sh
python3 tools/dynamics.py
python3 tools/scripts.py --class SA2LobbyPlayerController --lines 285:345
python3 tools/scripts.py --class SA2LobbyPawn --lines 438:462
python3 tools/scripts.py --class SA2Pawn --lines 727:744
python3 tools/scripts.py work/SuddenAttack2/SA2Game/Script/Engine.u --class RB_BodySetup --lines 41:46
```

Use `--archive` for an alternate mesh archive, `--content` for the extracted `SA-RE` folder and `--out` for the output asset directory. The converter uses `work/second/SuddenAttack2Assets.zip` if present, otherwise the nested archive in `Sudden Attack 2.zip`. Repeat `--family` to select particular characters.

## Evidence for the motion

In matches, both chest bones rotate relative to the upper spine in 141 of the 176 movement clips for each of the 12 female characters. These include running, strafing, jumping and landing. The client uses those rotations and the original skin weights. The female physics asset defines no separate rigid bodies for these bones. The [movement test](../tests/test_locomotion.py) removes torso rotation before measuring each track.

* `SA2LobbyPlayerController.RefreshMainLobbyActor` assigns the family's mesh, physics asset, animation sets and animation tree, then attaches hair and bag. The inventory preview uses a separate `SA2LobbyPawn`. It equips the primary weapon and plays its idle animation. The selection animation runs once at rate 1 and then hands off to the loop.
* Export 127 in `SA2Weapon_M4A1.upk` names `Lobby_AR_M4A1_Select` and `Lobby_AR_M4A1_Idle`. In `Anim_Facial_TP_Female.upk` exports 92 and 91 contain 45 and 1,089 samples over 1.533 and 36.267 seconds. The male equivalents at 84 and 83 contain 46 and 1,112 samples over 1.5 and 37.033 seconds. The tracks include helper bones that move relative to their parents. For example, the female idle contains independent rotation keys for `Bone001-Breast-L001` and `Bone001-Breast-R001`. Both influence the body in all 12 female PSKs. No additional spring, cloth or rigid-body control for those helpers was found. The preview uses the authored motion directly.
* `SA2FamilyInfo_Female_Lobby.upk` export 1 references `PC_TP_Female_PhysicsAsset.PC_TP_Female_Physics` and `AnimTree_Third_Person.AT_Lobby_Female`. The latter, export 153, includes full-body and facial slots. Physics asset export 1 has 32 bodies and 31 constraints. Only nine hair joint names overlap the weighted PSKs. Three older `Bone-Ponytail*` joints use an incompatible naming scheme and hierarchy. The male physics asset has 20 bodies, 19 constraints and no matching hair constraints.

| Family | PSK bones | Body exports | Constraint exports | Nominal swing and twist angles |
| --- | --- | --- | --- | --- |
| Leona, `f_red01` | `BoneHair_Ponytail001` to `003` | 39, 41, 64 | 102, 103, 126 | 35°, 25°, 20° |
| Viper, `f_red02` | `BoneHair_B_R01` to `R03` | 36, 37, 38 | 99, 100, 101 | 35°, 30°, 20° |
| Viper, `f_red02` | `BoneHair_B_L01` to `L03` | 65, 66, 35 | 127, 128, 98 | 35°, 30°, 20° |

Leona's weighted fourth segment follows the third. Export 126 stores the nominal angle but omits the enable flags. The converter keeps that angle as a conservative bound. Miya and Yasmin have animated `BoneHair_A*` and `BoneHair_F*` strands with no corresponding physics bodies. Characters without matching constraints retain all motion from their animation tracks.

## Runtime and limits

Each of the 18 `build/assets/preview/<prefix>soldier.dyn` text files begins with `DYN1 boneCount jointCount`. A zero joint count is valid. Each row stores the first and last PSK bone indices in an unbranched subtree, three coordinates of the pivot in bind space, a unit vector along the strand, the source capsule length including both rounded ends and the nominal limit in radians. Indices start at zero. The final strand tip continues along the previous link where the PSK has no child bone.

`sa::Dynamics::load(prefix)` clears the state on character changes. Pass freshly interpolated row-major 3×4 skin matrices, monotonic time in seconds and the actor yaw in radians to `update` before skinning. A stationary preview starts with unchanged matrices. Rotation moves each link against its tangential motion. A damped pendulum restores the authored orientation, rotating each affected subtree about the current animated pivot. Long gaps and abrupt jumps clear the response. During a match, each player starts with a copy of the character's resting parameters. The sampler updates the hair after applying aim offsets. If the preview data are missing, gameplay uses only the secondary motion in the clips.

The drag response is an approximation. The original preview sets actor physics to `PHYS_None`. Its physics asset is assigned, but no hair body explicitly enables `bAlwaysFullAnimWeight`. The check in `SA2Pawn` and the field descriptions in `Engine.u` exports 27983 and 28461 leave continuous physics blending unconfirmed. For the added motion the runtime assumes gravity of 980 mesh units per second squared, damping ratio 0.65, input scale 0.12, a cap of one third of each nominal angle and time steps of at most 1/120 s. In a match, the tips also react to acceleration. A contact correction limits extra penetration into the head, neck and shoulders relative to the authored pose. The preview retains the turn response alone.

## Movement in a match

The movement bank supplies the stride, weapon actions and secondary animation. The jump blend transfers the female rigs' hair and chest helper transforms relative to their animated head and upper spine into the active weapon pose. The gun keeps its grip during takeoff and landing.

On top of those poses, each living player has a damped response to acceleration, braking, rotation, stance changes, takeoff and landing. Translation stays in world space until the pose is evaluated. The solver bends three spine segments and counter-rotates the neck and head at their posed pivots. Descendants and the weapon socket inherit each parent's rotation. The male skeletons have two bone orderings. The spine index in the movement bank determines the neck index. Gaps over 250 ms, large position corrections and abrupt turns reset the response.

The swing caps come from the constraints in `PC_TP_Male_PhysicsAsset` (exports 63, 64, 68, 67 and 70) and `PC_TP_Female_PhysicsAsset` (104–108). The lower spine uses 10° on male rigs and 7° on female rigs. The next four caps are 10°, 5°, 5° and 10°. Response strengths, damping and distribution across the joints are estimates. The arms and legs respond to acceleration with separate damping. The solver rotates each elbow around the line from shoulder to wrist and each knee around the line from hip to ankle. This keeps both ends of the chain and the authored bend intact. The [rigid-body solver](ragdoll-rig.md) takes over on death, including when the player's own body was hidden by the camera.

Both the client and server apply the same correction before sampling the 23 damage nodes. `tests/locomotion.cpp` compares the rendered and server centers over 120 steps per character, checks the reparented tracks and compares the response at 30, 60, 144 and 240 Hz. Network timing and interpolation can still produce differences between peers.

### Verification

For each generated pose, start from zero yaw, turn at 4 rad/s for 0.4 s and hold still. At 60 Hz the rifle idle test moved the most affected hair vertex by 6.51 mesh units on Leona and 4.07 on Viper relative to the same clip without drag. Across all nine preview clips for both characters the residual difference fell below 0.003 mesh units after one second at rest. Only matrices 31–34 on Leona and 11–13 and 15–17 on Viper changed. A separate test with identity transforms and a mirrored Y axis confirmed that the other 16 families' matrices stayed unchanged during the turn.
