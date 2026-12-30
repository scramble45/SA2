# Warehouse map and navigation

The Warehouse match uses mesh placements, spawn points and collision shapes read from the supplied client. The replacement server and client share a compact collision file. Only the renderer needs the textured triangle batches.

## Rebuild and verify

After [extracting the client](archives.md), run these commands from the repository root. The package reader uses Python's standard library. Navigation also needs NumPy. The route test uses C++17.

```sh
python3 tools/level.py --collision build/assets/warehouse.txt --json work/level/placements.json
python3 tools/navigation.py
c++ -std=c++17 -O2 -Iserver tests/routes.cpp -o build/routes
./build/routes
```

The optional JSON records actor transforms, material overrides, spawn transforms, local brush vertices and bot track references. To inspect another copy of this build, pass the path to its `SA2Game/Content/SA-RE/Umap/WareHouse` directory as the positional argument to `level.py`. The collision and navigation builders assume this specific map.

* `warehouse.txt` contains 874 axis-aligned boxes and 16 player starts. Each `box` row lists minimum XYZ and maximum XYZ. Each `spawn` row lists the team, XYZ at foot level and yaw in radians. Coordinates are Unreal units with Z up. Yaw zero looks toward +X.
* `navigation.txt` contains 3,892 connected waypoints. Each row gives foot-level XYZ followed by zero-based indices of neighboring rows. The graph is bidirectional with 27,474 directed edges. Regenerate it whenever the collision model changes.

The generator checks spawn clearance and graph connectivity. The route test then walks every starting point to each opposing starting point in both directions using the server's pathfinder and movement code. It passed all 128 walks with a 30-second simulated limit per walk and a 32-unit arrival tolerance. This isolates ground movement from combat, network latency and changes in enemy position.

## Package evidence

[Archive identities and REA evidence](archives.md) cover the containers. The following observations come from directly reading the extracted UE3 version 870/109 packages. Export numbers are one-based and specific to this build.

| Package | Observed contents |
| --- | --- |
| `Final_WareHouse_P.umap` | Exports 36–51 are 16 `SA2TeamPlayerStart` objects. Eight specify `TeamNumber=1`. The other eight omit that property and form the opposite spawn cluster. The reader assigns those to team 0. |
| `Final_WareHouse_ArtData.umap` | 933 `StaticMeshActor` exports. For example, actor 1341 points to component 2328, whose `StaticMesh` is import 350. |
| `Final_WareHouse_ArtEnv.umap`, `_FX.umap` and `_Bot.umap` | These add 1, 20 and 1 static mesh placements respectively. All 955 placements together reference 220 distinct meshes across 42 packages. The renderer can omit special effects and unsupported materials. |
| `Final_WareHouse_LD.umap` | 52 blocking volumes contain 57 convex shapes. Export 1 points to brush component 54 with tagged `BrushAggGeom.ConvexElems`. |
| `Final_WareHouse_Bot.umap` | 1,569 `SA2TrackBotMoveNode` objects include layers and links for actions such as drops, jumps and grenade throws. The JSON preserves node positions and links. The replacement bots follow the generated ground graph. |

The reader resolves signed Unreal object references, component properties and package names case-insensitively when locating mesh assets. It combines actor scale, pivot and rotation before adding world translation. One full Unreal rotation is 65,536 units. In this map the location type `XVector` stores a zero word followed by a float for each axis. The reader rejects nonzero leading words because their meaning is unknown.

## Where the approximation matters

The collision builder follows static mesh `BodySetup` references into `AggGeom.ConvexElems` and combines these shapes with level blocking brushes. This yields 607 world-space convex shapes before filtering and subdivision. Decorative meshes can have no simple collision. The server uses boxes for movement and hit tests, so sloping surfaces, angled props and door edges differ from the original PhysX shapes. Stair slices span the gap between the lower asphalt at Z 1176.9 and the main floor at Z 1242. The four angled door leaves have a slightly smaller collision footprint to keep the exits passable for a square pawn.

The [player defaults](scripts.md) give a 24-unit radius, 128-unit standing height and 28-unit maximum step. Navigation checks support at that width and adds four units of clearance around vertical blockers. The grid uses 32-unit spacing in open areas and 12 around the doors. It excludes the elevated ducts and routes requiring jumps. The route test verifies that both spawn rooms connect through the main floor. It does not establish that every original movement trick, collision surface or scripted bot action is reproduced.

## Checking the rendered positions

Run `python3 tools/warehouse.py` and `python3 tests/placements.py` after extraction. The renderer uses 955 static meshes and two cloth actors in their reference poses. The audit in `build/assets/warehouse.json` records source names, transforms, textures and vertex offsets. The test recomputes positions by sequential rotation about each axis and compares all 1,198,383 vertex positions in the render batches against those coordinates. Both paths share the same UE3 package and mesh readers. This checks transform application and serialization independently of collision, without verifying the original engine's final frame.
