# Map collision, team starts and preview cameras

The supplied UE3 maps contain 186 team starts outside [WareHouse](level.md). All 12 additional maps with opposing teams have usable starts and routes in both directions. The remaining three scenes have preview camera positions. See [map art](map-art.md) for the separate geometry and lighting conversion.

## Rebuild and check

Run these commands from the project root with a [local game directory](archives.md), Python 3, NumPy, Pillow and a C++17 compiler.

```sh
python3 tools/map_collision.py
python3 tools/penetration.py
python3 tools/preview_cameras.py
python3 tests/test_map_collision.py
make check-movement
g++ -std=c++17 -O3 -Wall -Wextra -Iserver tests/map_routes.cpp -o build/map-routes
build/map-routes > build/map-coverage.json
```

The collision and preview builders accept `--content` for the extracted `SA2Game/Content` directory and `--out` for the destination, normally `build/assets/maps`. To rebuild just two maps, run `python3 tools/map_collision.py Mansion Salvatore`. After changing collision, run `python3 tools/penetration.py` in the standard build tree to refresh cover indices. The route test accepts an optional path to a full set of maps. Each map keeps its original directory name.

- `warehouse.txt` contains axis-aligned boxes as `box minX minY minZ maxX maxY maxZ` and player starts as `spawn team X Y floorZ yaw`. The shared world loader uses Unreal units, Z up and radians.
- `navigation.txt` contains one `X Y Z` point per line followed by its neighbors' zero-based row numbers.
- `collision.json` records the original actor name and XYZ, grounded XYZ, team and yaw of every start. It also records counts for source hulls, skipped extreme brushes, exported boxes and connected navigation points.
- `camera.txt` stores one row of `X Y Z yaw pitch` for a preview scene. The position is at eye level.

## What the tests cover

The [per-map results](map-coverage.json) record **1,530 successful routes out of 1,530** in the supplied build. The C++ test loads every generated collision file and graph using the game server's own code. It checks for unobstructed standing room, support directly underfoot and a matching waypoint at every start. It then walks from every start to every opposing start, including the reverse trip. The pawn follows the shortest graph path using forward movement at 60 ticks per second, with acceleration, gravity and step-up collision enabled. It has 50 seconds to reach within 32 units of the destination. The longest recorded trip took 2,183 ticks, about 36.4 seconds.

| Map | Starts per team | Spawn floor Z | Successful routes |
| --- | ---: | ---: | ---: |
| 3Supply | 8 | 29 to 90 | 128 |
| ASupply | 8 | 29 to 90 | 128 |
| CastleTown | 8 | 1,248 to 1,344 | 128 |
| CrossCounter | 8 | 256.3 to 260.9 | 128 |
| Duo | 3 | 784.9 | 18 |
| MGarden | 8 | 258.1 | 128 |
| Mansion | 8 | −160 to 138 | 128 |
| NigerDelta | 6 | 1,280 to 1,568.4 | 72 |
| RadarSite | 8 | 0 to 24 | 128 |
| Salvatore | 8 | 472 to 748 | 128 |
| StormVill | 12 | 733.2 to 739 | 288 |
| Waterfall | 8 | −145 to 84.8 | 128 |

WareHouse has a separate 128-route test because its starts sit between grid points. Together the suites cover 1,658 routes between 202 spawns on 13 maps.

### Direct crossings

A route between spawns can succeed even when one staircase is blocked. `make check-movement` runs [direct walking tests](../tests/ladders.cpp) across 25 selected paths spanning all 13 maps. The test starts a standing pawn at rest every eight units across each approach, walks straight to the far landing, then tests the return trip. Each tick must preserve ground contact, headroom and the 28-unit step limit. The pawn must finish within one tick's walking distance of the target without jumping or taking a detour.

All 646 direct crossings passed. With the previous tables, 42 of those runs failed across Cross Counter's blue ramp, Radar Site's office stairwell and Storm Vill's diagonal center ramp. The suite separately checks Mansion's marble stairs and blue spawn steps, eight Salvatore floor locations and all nine ladders.

The [running jump test](../tests/running_jumps.cpp) tries eight headings from each waypoint on all 13 maps. It jumps if seven ticks of acceleration reach full speed. After landing above step height, the pawn walks forward for up to 180 units and follows any drop to the next landing. The previous tables produced 1,920 out-of-bounds falls on 3Supply and 564 on StormVill. With the updated geometry, 647,565 running jumps produced no out-of-bounds falls or solid overlaps. Of 49,774 raised landings, 26,046 rested on an edge and 6,400 on a corner. The test followed 10,343 walk-offs. These counts describe simulated approaches and include repeated visits to the same surfaces. The test does not cover every possible takeoff position or player collision.

## Dedicated server navigation

`make package-server` runs `tools/walk_links.cpp` against the source tables before packaging. It checks standing clearance and floor support at each waypoint, then walks each directed link from rest for up to half a second. A walking link fails if it enters ladder movement, misses the eight-unit horizontal arrival radius or arrives more than one step above or below the waypoint. The packager retains the component reachable in both directions from the first spawn and fails if any other spawn loses access. It writes the result to a temporary directory, leaving the source navigation and player collision unchanged.

The current tables have 83,330 supported waypoints and 594,140 directed links. The filter kept every waypoint and removed 40 links across Mansion (14), NigerDelta (14), MGarden (5), Salvatore (3), Waterfall (2), RadarSite (1) and StormVill (1). `make check-hosting` walks all 1,658 spawn routes again using the extracted deployment archive. It also checks a synthetic wall detour and a one-way trap.

## Geometry and navigation

`tools/level.py` reads the supplied UE3 870/109 map and asset packages. It resolves each `BlockingVolume` brush and the simple convex bodies of collision-enabled placed static meshes into world coordinates. The additional maps use the same placement transform as WareHouse. The converter preserves each `SA2TeamPlayerStart` XY to 0.001 unit and converts its yaw from 65,536 units per turn to radians. The spawn Z is the closest supported standing surface to the usual actor center minus 66 units. The largest difference from that estimate was 15.1 units at RadarSite.

The server uses a square pawn with a 24-unit half-width, 128-unit standing height and 28-unit maximum step. A single box around a slanted wall can seal a corridor. The converter samples convex sections along diagonal walls at intervals up to 32 units and divides rising faces into steps. It rounds boxes to tenths, removes duplicates and discards degenerate geometry. Six CastleTown brushes and one RadarSite brush with vertices beyond 30,000 units reach toward the editor world boundary and are omitted. This approximation can change the shape or blocking behavior of individual edges.

Several areas needed extra geometry handling.

- **3Supply** places the B warehouse walls and props on `InterpActor` components. The converter reads the initial visible layout and includes its 58 additional collision boxes, leaving the alternate layout hidden.
- **StormVill** has visible walkways around the blue courtyard with no simple hulls. The converter samples upward triangles on `Blue01_SM02`, `SM03` and `SM10` at 12-unit spacing, producing 11 support boxes.
- **MGarden** uses the full 65 × 65 terrain grid from `Final_MGarden_ArtData.umap`, export 2426. Its 4,225 positions match the distinct positions in the rendered 9 × 9 terrain components. Each 76.8-unit cell uses its four corners' mean elevation rounded to four units.
- **CrossCounter** has a tapering construction ramp. Its isolated corners show the same rise as its broad treads. The converter prefers the direction between broad treads to avoid turning a slope into a wall.
- **RadarSite** has a sloping ceiling under a flat roof. The converter slices the underside to retain headroom along the office stairs.
- **Mansion** uses the placed marble treads for the diagonal pool stairs and a missing rise near blue spawn.
- **Salvatore** lacks simple ground hulls beneath 13 of its 16 starts. The converter samples selected outdoor ground, church floor and stair triangles on a 20-unit grid and retains distinct walking levels, including the side aisles and doorway supplied by the church's lower-detail mesh. At `SA2TeamPlayerStart_2` one section of the diagonal `BlockingVolume_23` is shortened by 3 units on Y to clear the square pawn.
- **StormVill and Salvatore** use two-axis ramp sampling on large diagonal approaches, including the sloping sections of `SV_Architec_FloorA_CenterFloor01_SM03`. Sampling the projected upper face on a 20-unit grid preserves the elevation changes across the width of the ramp.

The navigation builder starts at the original grounded player positions and expands in eight directions on a 32-unit grid. It checks intermediate heights, permits overlapping walkable levels and allows 10 units of extra clearance near walls. NigerDelta uses 4 units for the narrow route across the ship. The builder rejects disconnected team starts. The resulting graph is derived from the shared collision model. The original bot tracks, where present, do not determine the exported routes.

## Preview evidence

These scenes have no pair of opposing `SA2TeamPlayerStart` teams. Previewing them does not start a campaign, run wave AI or replay lobby cinematics.

| Directory | Camera source | Position and direction |
| --- | --- | --- |
| First_5min | `Final_F5min_P.umap` export 25, `PlayerStart_0` | (−5984, 26448, 2266), yaw −0.883573, pitch 0 |
| WaveDefence | `Final_WaveDefence_P.umap` export 220, `SA2TeamPlayerStart_0` | (−3485.418, 2650.968, 108), yaw −1.570796, pitch 0 |
| Lobby | `Final_Lobby_P.umap` export 25, `CameraActor_0` | (−2463.153, −548.694, 1253.050), yaw −1.386719, pitch −0.101243 |

First_5min uses the single persistent player start. Its floor is `BlockingVolume_8` in `Final_F5min_AIPlan.umap` export 1672 at Z 2158. WaveDefence uses the first of four team-zero starts. Its floor is `BlockingVolume_392` in `Final_WaveDefence_LD.umap` export 326 at Z 0. Both use the compatibility client's 108-unit standing eye height above the supporting brush. Scenario scripts may reposition a player after spawning.

Lobby contains several cameras. Its main Kismet event `SA2LobbyEvent_Camera_Main` at export 291 points to `SeqAct_SetCameraTarget` at 322. The action's `Cam Target` link points to variable 370, whose `ObjValue` is `CameraActor_0`. The exporter reads that chain and preserves the camera's position and orientation.

The playable build's main Lobby camera ray intersects ParkingBooth02, StaticMeshActor_79 component 669, at about 41 and 66 units. Its converted glass is opaque. The preview uses a 105-unit near plane at the main camera and reduces it to the standard 2 units with distance, preserving the camera transform. This is an approximation and may clip nearby props. The glass shader and background rendering still differ from the source.
