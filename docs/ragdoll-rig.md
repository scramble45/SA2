# Full-body falls and corpse rigs

Build the [base player models](models.md) and additional families first. From the project root, run the following commands.

```sh
python3 tools/ragdoll.py
python3 tools/articulation.py
python3 tests/test_rig.py
```

## Articulated characters

The [profile converter](../tools/articulation.py) writes one private `soldier.phys` (PHS1) beside each `soldier.rig`. Each profile has 20 rigid bodies connected by 19 joints, with three extra hair bodies on Leona and six on Viper. It selects the physical ancestors of weighted bones and stores the original compound boxes, capsules, spheres, joint frames and angular limits. The converter calculates the center of mass and principal axes of inertia from the shapes. The client normalizes the relative masses to a total of 70 kg for each character.

The [client](../client/articulation.hpp) tracks two consecutive animated poses even in first person. At handoff, each rigid body inherits its own motion and spin. The player's velocity supplies the overall translation. A localized hit adds an impulse to one body. A standing headshot can instead start with the authored death clip. The solver handles nonadjacent limb contacts, elbow and knee hinges, swing and twist limits and nearby map boxes. Each corpse has its own simulation, so bodies cannot block other players or collide with other corpses.

Simulation advances at 120 Hz with 2 to 64 smaller steps based on speed. Rendering interpolates the result and closes residual joint gaps over the first 100 ms. These corrections leave the next contact calculation unchanged. The client keeps the original skin weights. This is an approximation of the source game's PhysX behavior. Mass normalization, damping, contact resolution and the selection of a death clip can all affect the result.

Building the client requires CMake, curl and tar with xz support. The [build script](../tools/physics/build.sh) verifies the pinned Bullet 3.24 source archive and statically links the solver on both platforms. Run `make check` for [90 falls](../tests/articulation.cpp) across all families, thin floor and wall contacts, bone continuity, settling and frame-rate checks. Run `make check-render` to see the handoff from live poses and the headshot clip.

## RIG1 data and fallback simulation

The following sections describe the reduced solver for older packs. New profiles still use the rig's reference poses to select the handoff frame and align the root.

The converter writes 18 files, about 26 MiB total, alongside the corresponding soldier models. The defaults are `build/assets/soldier.rig` for Blue01 and `build/assets/red-soldier.rig` for Red01. Each other player uses `build/assets/characters/KEY/soldier.rig`. The optional arguments `--archive`, `--content`, `--out` and repeatable `--family` follow the [sidearm builder](sidearms.md). Generating the pistol and knife files is optional.

### Input and pose

The converter uses the supplied third-person body, hair and bag PSKs from `SuddenAttack2Assets.zip`. It applies the first sample of `D_Head_B` from `Anim_PC_Third_Male.upk` export 2194 and `Anim_PC_Third_Female.upk` export 1853. The PSKs each use an 81-bone male or 117-bone female skeleton. The converter reuses the model builder’s texture grouping and face filtering so the rig's rest positions exactly match the body's first `soldier-death.frames` row. The four rifle batches and all weapon vertices are excluded.

The reduced rig has 18 points. All except the head use animated joint origins. The authored head pivots sit at the base of the skull. The converter places joint 3 at the center of the original physics shape by transforming its local center with the head bone's world transform. The male shape is a sphere of radius 11.14 and the female shape is a capsule of radius 8.66 and length 5.15. Their centers in local bone space are (9.295, −0.591, 0) and (10.005, −1.376, 0), respectively.

### Blue01 example

Coordinates below are rounded to two decimal places in unscaled model space. X is forward, Y is right and Z is up. The pose includes the fall clip's root translation. To place the pelvis over a gameplay origin, subtract its horizontal offset from **both** joint and mesh positions before applying the same model scale and yaw to each.

| ID | Parent | Point | Original bone | X | Y | Z |
| ---: | ---: | --- | --- | ---: | ---: | ---: |
| 0 | — | Hips | Bip001-Pelvis001 | 40.07 | 2.29 | 86.54 |
| 1 | 0 | Spine | Bip001-Spine002 | 39.75 | 4.03 | 114.71 |
| 2 | 1 | Neck | Bip001-Neck1 | 57.44 | 1.66 | 140.91 |
| 3 | 2 | Head center | Bip001-Head1 | 69.13 | −0.28 | 150.43 |
| 4 | 2 | Left shoulder | Bip001-L-UpperArm001 | 46.27 | −15.78 | 140.59 |
| 5 | 4 | Left elbow | Bip001-L-Forearm001 | 25.19 | −28.36 | 136.65 |
| 6 | 5 | Left wrist | Bip001-L-Hand001 | 14.76 | −48.19 | 123.30 |
| 7 | 2 | Right shoulder | Bip001-R-UpperArm001 | 58.25 | 22.01 | 138.81 |
| 8 | 7 | Right elbow | Bip001-R-Forearm001 | 51.75 | 45.34 | 133.14 |
| 9 | 8 | Right wrist | Bip001-R-Hand001 | 57.39 | 67.72 | 121.01 |
| 10 | 0 | Left thigh | Bip001-L-Thigh001 | 37.44 | −7.69 | 87.05 |
| 11 | 10 | Left knee | Bip001-L-Calf001 | 38.41 | −19.33 | 48.33 |
| 12 | 11 | Left ankle | Bip001-L-Foot001 | 12.29 | −20.19 | 14.72 |
| 13 | 12 | Left toe | Bip001-L-Toe001 | 22.55 | −26.30 | 0.81 |
| 14 | 0 | Right thigh | Bip001-R-Thigh001 | 42.71 | 12.27 | 86.04 |
| 15 | 14 | Right knee | Bip001-R-Calf001 | 37.06 | 17.38 | 46.33 |
| 16 | 15 | Right ankle | Bip001-R-Foot001 | 3.52 | 26.28 | 21.65 |
| 17 | 16 | Right toe | Bip001-R-Toe001 | −0.55 | 25.22 | 3.81 |

### File format

Values are little-endian. A 12-byte header contains the ASCII bytes `RIG1`, uint32 joint count 18 and uint32 body vertex count. The next 216 bytes hold 18 float32 XYZ triples in the table's order. Starting at byte 228, each body vertex occupies 32 bytes.

| Record offset | Type | Contents |
| ---: | --- | --- |
| 0 | float32[3] | Rest position in model coordinates |
| 12 | uint8[4] | Segment IDs in descending weight order |
| 16 | float32[4] | Corresponding normalized weights |

The segment ID is the child point. For instance, ID 5 moves the upper left arm from shoulder 4 to elbow 5. ID 0 is padding and always has zero weight. For a vertex `v` and a segment from parent `p` to child `i`, let `R_i` rotate the rest segment to its new direction. Sum each nonzero influence's contribution `weight × (new[p] + R_i × (v − rest[p]))` in a common coordinate system. Reuse the soldier model's textures and UVs.

The converter maps the pelvis and lower lumbar region to segment 1, upper torso to 2, neck, head and hair to 3. Clavicle and shoulder helpers drive the neck-to-shoulder segments. Hip helpers drive the pelvis-to-thigh segments. Fingers follow forearms and toes follow feet. Smaller helper bones inherit the nearest mapped ancestor. For each point, the converter sums original `RAWWEIGHTS` by segment and normalizes the result. No point required dropping any nonzero influence.

### Physics evidence and limits

The source packages under `Character/CH_Original/PC_Original/PC_Third_Person` include a male physics asset with 20 body setups and 19 constraint setups, and a female asset with 32 bodies and 31 constraints, including hair. The two files are identified below.

| Package | Head body export | SHA-256 |
| --- | ---: | --- |
| PC_TP_Male/PC_TP_Male_PhysicsAsset.upk | 31 | `e17526cfb7fc603dcc767c1a76422d9fc2b92b51acebe9989228e3309b2ae794` |
| PC_TP_Female/PC_TP_Female_PhysicsAsset.upk | 46 | `17dfe49446f545caf77d5ec6f053aa39d7bfbfc6ff1bc7d2e520aade1b4cc6cf` |

Selected right-side collision radii and first swing limits are listed for reference. The joint limits are in the original constraint frames, which differ from the simplified segment axes. They cannot be used directly as absolute bend angles.

| Part | Male radius | Female radius | Male swing 1 | Female swing 1 |
| --- | ---: | ---: | ---: | ---: |
| Upper arm | 5.34 | 4.34 | 60° | 60° |
| Forearm | 4.46 | 3.13 | 55° | 55° |
| Thigh | 7.85 | 7.46 | 50° | 45° |
| Calf | 6.81 | 5.66 | 50° | 45° |

The rig is a reduced skin for a local solver. It estimates mass ratios from the original shapes, but omits full inertia tensors, joint frames, twist limits, exact collision primitives and independent hair motion. Segment directions alone leave axial rotation undetermined. The Python tests check all 18 families against their original posed meshes, validate segment proximity, check the position of the head shape and verify normalized weights. They do not simulate collisions or verify runtime fall behavior.

### Local simulation

For an immediate fall, Aftershock uses the last visible third-person pose. Each player keeps their own bone transforms and recoil sample. At death the client rebuilds the body mesh once and places the 18 rig points on that pose, including any crouch or jump. It estimates limb velocities from consecutive poses, removes their mass-weighted mean and adds the pawn's velocity once. This preserves the swing of the limbs without doubling forward speed.

The client discards poses older than 200 ms or displaced by 100 level units or more. It also clears them across respawns, character changes and new rounds. When no recent skeletal pose is available, including for the local first-person player, the solver starts from the original fall rig. The [movement tests](../tests/locomotion.cpp) compare the last visible mesh with the first unconstrained physics pose for all 18 characters during a stride, crouch and jump.

After the skin records the builder appends the other nine joint frames of D_Head_B, each 18 XYZ triplets. SA2Pawn #39304 lines 2672–2728, 2953–3000 and 5330–5380 guide the transition. A grounded standing headshot plays the recovered clip. Loss of support, a wall, or the end of the clip transfers the last sampled pose and motion to physics. Other hits and airborne deaths use physics immediately. The server supplies the victim ID and impact direction with each kill. Corpses are cosmetic, last five seconds and have no effect on live player movement or damage.

The replacement solver runs at 120 Hz with distance constraints and a contact pass against the server map boxes. It checks for rest at three seconds. Point radii follow the simplified shapes above. Friction, impulse response and bend limits are approximations. The original SA2FamilyInfo death selector has many more clips. The camera, linear skinning and local collision solver do not reproduce all its transitions or the native PhysX simulation. The C++ test in `tests/physics.cpp` checks 36 floor and wall cases across all families and verifies the transformed rest mesh.

### Hit location and contact checks

`SA2Pawn` lines 2588–2597 cap inherited velocity at 500 in DoRagDoll. Lines 2764–2809 and 2817–2837 compute an impulse and apply the velocity change at the hit. The default weapon in SA2Game.u export 29204 specifies a magnitude of 25. The three current weapon archetypes specify a multiplier of 300 when unsupported. CheckPawnBase checks eight units below the mesh. The client approximates that support test with a ray below the pawn. It assigns the velocity change to the nearest joint surface to the server-reported hit, or the head for headshots. A legacy hit without coordinates defaults to the upper torso. Clip-driven falls transfer the sampled motion instead.

Fast joints now sweep against expanded boxes during both integration and constraint correction, removing inward velocity while allowing sliding across up to three contact planes. The fixed timestep accumulates in double precision and discards frame time beyond 250 ms to limit catch-up after a stall. The regression in `tests/physics.cpp` drives a joint into a thin wall and floor in one step, then compares every joint after the same unsupported hit at 4, 5, 8, 10, 30, 60, 62, 84, 120, 144, 240 and 1,000 frames per second. These results cover the replacement solver. The [UE3 physics overview](https://docs.unrealengine.com/udk/Three/PhysicsHome.html) describes the original PhysX implementation.

### Mass, contacts and timing

The solver uses relative masses from the male and female physics assets. Run `python3 tests/test_rig.py` with the original content installed to check the values in the client. The converter sums the volumes of each body's boxes, spheres and capsules. It applies the 0.75 exponent and body scale from [UE3 UpdateMassProperties](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Development/Src/Engine/Src/UnPhysAsset.cpp#L1868-L1886) before splitting each long body between its endpoints. This assumes uniform density and default instance scales. Normalizing to the pelvis removes the common unit conversion. The original rig file layout remains unchanged.

The solver sweeps overlapping spheres between shoulders, elbows, wrists, hips, knees and ankles. Each contact distributes displacement by leverage and inverse mass. It removes inward speed and preserves sliding. Extra constraints separate nonadjacent joints when they get too close. They cannot prevent all overlaps between rotating limbs. The 864 contact checks cover thin rails and vertical strips across all families at high speed, at low speed and from shallow penetration. They check for tunneling and for increases in kinetic energy.

For fatal G400 and RPG7 hits, the client estimates impulse falloff from the victim center to the explosion using SA2Pawn.GetRadialImpulseScale and the shared damage radius. Server damage is unchanged. Rendered poses interpolate between completed steps, which adds at most one 120 Hz interval. New bodies skip any part of their first frame before the death or animation handoff. Scenery follows the server clock with up to 10 percent drift correction to avoid running the helicopter backward during packet jitter.
