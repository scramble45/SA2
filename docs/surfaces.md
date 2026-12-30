# Footstep surfaces

SA2Pawn lines 2349–2356 select ladder cues separately from ground contacts. Both directions use the same cue on each of the nine ladders. MGarden uses export 5 (wood), NigerDelta uses export 6 (three simultaneous random layers), and the other five ladders use export 4 (metal) in SA2_Char_Footstep. The mixer draws without replacement from each layer. Positional playback uses the cue radii 100 and 1216. Ladder and floor contacts share the timing rules below.

## Timing

SA2Pawn.UpdateSA1Bob (1774–1898) and lines 1949–1975 drive local footsteps. Default__SA2FamilyInfo export 13791 sets running to 1.5 cycles/s and walking to 1 cycle/s. The client advances once per input tick, skipping prediction replays. Each half-cycle can emit one foot contact. Walk and crouch suppress local stride sounds. SA2CameraOffsetMgr.Wave_Slow shapes the 100 ms rise and fall, sharing the phase with [weapon sway](locomotion.md#first-person-sway). Equipment-specific velocity scaling and ghost-step skills remain unverified.

For other players, [the movement exporter](locomotion.md) writes 200 AnimNotify_Footstep events to `movement/contacts.txt`. Each row records sex, weapon group, gait, direction, normalized time and FootDown. Every active run loop has two contacts. Among walking clips only AR forward and backward have contacts. Crouched movement clips contain none. The renderer chooses the higher-weight directional track and emits events crossed by its animation phase, including loop wrap. SA2Pawn.PlayFootStepSound (2299–2328) excludes first-person playback and checks distance squared against 9,000,000. Packs without the table keep the older 104-unit remote timing.

Run these commands after building [map art](map-art.md), collision and navigation. The exporter requires the extracted PC client, Python 3, NumPy, Pillow and FFmpeg. For a smaller run, append one or more directory names such as `WareHouse MGarden` to either command.

```sh
python3 tools/surfaces.py
python3 tools/surfaces.py --check
```

Each map with two teams has a `build/assets/audio/<Map>.surfaces` table. Every row gives a rectangle and the sampled floor elevation in UE units. The fields in order are `minX minY maxX maxY z Surface`. For example, the first row in the WareHouse build is

```text
-1624 -904 -1608 -872 1468 Metal
```

Include the lower X/Y bounds and exclude the upper bounds. At the player's feet, use the matching rectangle with the nearest Z within 24 units. The height check separates stacked floors. Fall back to Stone when there is no nearby sample.

The companion `surfaces.txt` uses the [sound bank](audio.md) format with columns for playback key, source package and wave export. The package `SA2_Char_Footstep.upk` contains four PC sound effects each for Clay, Fabric, Glass, Metal, Plastic, Rubber, Snow, StagWater, Stone and Wood. The keys use the exact spelling of each surface. For example, `stepWood0` and `stepWood2` are left steps and `stepWood1` and `stepWood3` are right steps. The Stone samples matched the existing four default footstep WAVs byte for byte. Snow is available in the sound bank but does not occur in the 13 exported tables.

## Evidence and confidence

The source for each surface is an actual physical material reference. Component overrides take priority. The exporter follows section materials, material instances and parents to their physical material or mask. In `FX_PhysicsMaterial.upk` the 26 PhysicalMaterial exports point to SA2PhysicalMaterialProperty records. Their `MaterialType` fields preserve surface names even for variants such as the 3Supply door material. The exported tables preserve Water and StagnantWater for grenade explosions. Both use the StagWater footstep recordings and the G400 StagntWater bounce cue. Clay selects the Dust bounce cue. Each G400 entry in `ImpactInfos.upk` assigns the same sound to wall and floor bounces and has an empty impact particle reference. The rectangles describe floors, so a wall strike away from a mapped floor still falls back to Stone.

For masked sections the exporter reads the specified UV channel from the first LOD. It interpolates UVs across each triangle and samples the one-bit PF_A1 texture in `SystemMemoryData`. Mask decoding was checked independently against `WH_Architec_WindowA_OfficeWindow01_MIT01`. Its black material is Glass and white material is Metal. Reading the high bit first and mapping set bits to Glass agreed with the diffuse texture's transparent pixels at 99.34% of the 128 × 128 mask texels. This also places small water patches on the WareHouse concrete floor.

The table uses upward-facing render triangles on inclines under 45 degrees, sampled on a 16-unit XY grid and rounded to four units vertically. It merges adjacent samples with the same height and material. The checker found a surface at all 202 team starts and at 80,472 of 82,129 navigation points across the 13 maps. Those counts measure coverage. They cannot establish exact equivalence to UE3's runtime collision traces. Narrow props, overlapping surfaces, water boundaries, material transitions and routes outside the navigation bounds can differ. The sound files are original PC samples. Selection and timing remain playback approximations.

## Bullet impacts

Run `python3 tools/impact_surfaces.py` after rebuilding the map meshes and `python3 tools/callouts.py` after the base audio. Each multiplayer map has an optional `impacts.bin` table. IM01 associates WH02 vertex ranges with physical material IDs. Masked sections carry their authored UV channel and decoded mask pixels. The client projects the server collision point up to 32 units in either direction along the shot and samples the nearest visible structural triangle. Unresolved hits fall back to the floor table and then stone. Collision boxes can still differ from the visual mesh. Through sections suppress hard impact audio without changing server penetration rules.

ImpactInfos exports 2 and 9 map rifles and pistols to the same 12 material cues in SA2_Weapon_ImpactEffect. The bank contains 42 equally weighted variants across these cues. MMO maps to Stone. The minimum and maximum radii are 120 and 350 units. The base volume is estimated. This pass covers firearm audio. See [knife and bullet marks](weapon-fx.md) and [server cover](loadout.md#shooting-through-cover) for the separate contact and penetration rules.
