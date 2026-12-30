# What the server restores

The supplied scripts define a client-facing service contract. Running `python3 tools/server_contract.py` records 477 single-line CQ, CN, SA and SN declarations from SA2Server export 39428 in `work/contract.json`. The original transport, numeric identifiers, wire field types, account service, packet ordering across services and native UE3 net driver behavior are not recovered. See [startup tests](startup.md) and [client evidence](scripts.md).

The local client and server speak **SA2R4**, a replacement line protocol over TCP. It uses display names and room codes without original login credentials. They reconstruct a subset of the observed request/response and notification flow. The server simulates the match itself, so friends need only one connection. The original SA2RoomSystem also describes a host connecting through a separate Unreal listen server.

| Evidence in SA2Game.u | Implemented behavior |
| --- | --- |
| SA2ServerDev #39429, InGameWare at line 186 | Map ID 1, Warehouse, 16 players, one round, 100 kills or 600 seconds. Weapon limit ID 1 appears in the preset. The playable loadout includes the M4A1, USP45 and Gurkha. |
| SA2ServerImp.SA_CreateRoom and SA_JoinRoom | A successful create triggers join. Here a room code finds or creates a room on one server. The first entrant is captain. |
| SA2Server.CQ_ChangePlayerState, CQ_ChangeCaptain, CQ_SwapTeam and CQ_ChangeTeam | The server accepts ready/wait changes, captain transfer and pre-match team changes. A departing captain transfers ownership to a remaining human. The client starts automatically. |
| SA2ServerImp.SN_StartBattle, SA2RoomSystem.StartAsHost and StartAsClient | A new battle has an ID and a Warehouse map/game pair. A late join receives the existing ID with the new-battle flag cleared. |
| SA2ServerImp.SA_ReadyBattleSuccess | Match inputs wait for a positive ready acknowledgement tied to the current battle. |
| SA2Server.SN_EndBattleBegin, CQ_EndBattle, SA_EndBattle, SN_EndBattle | The server sends results, waits six seconds and returns the players to the ready cycle for a rematch. The six-second period is a local choice. |
| Default__SA2Game #3181 and Default__SA2PlayerController #6183 | Four seconds of spawn protection, ten-second network respawn. The standalone script path has a different three-second delay. |
| Default__SA2Pawn #4716 and M4A1 #127 | Movement, collision dimensions and weapon tuning are reported in the [script notes](scripts.md). Box-based hit regions, gravity and movement integration approximate the engine. |

The default client exchanges `SA2R4 <name>`, `CQ_CreateRoom <code> <map> <family>`, `CQ_JoinRoom <id>`, readiness or start, and `CQ_ReadyBattleSuccess <battle>`. The server replies with numeric result fields and notifications. The added `CQ_RoomCurrent` request returns the current roster. The `I` input carries sequence, button mask, yaw and pitch. `S` snapshots contain clock, scores, goal, intermission and pawn state including the acknowledged sequence. `H` carries the shooter, recipient, weapon and critical-hit flag for hit feedback. Updated servers append the world-space contact point, unit shot direction, head flag and fatal flag. Older four-field events still play the hit audio. A miss or a protected target produces no hit event. `K` reports a kill. Input simulation runs at 60 Hz, snapshots at 20 Hz. These rates and encodings are implementation choices. No client can submit its own position, damage or score. All rooms live in memory.

Tests in `tests/lobby.cpp` and `tests/network.py` cover the flow between these programs. Passing them establishes no retail wire compatibility. A 2016 [Warehouse recording around 3:17](https://www.youtube.com/watch?v=opUf8ACVqbo&t=197s) shows a 120-kill room. Use `--goal 120` to select that variation. The shipped InGameWare preset remains the server default.


## Additional maps and families

The shared catalog in `server/catalog.hpp` enumerates the 13 maps with two-team starts. The game server loads collision and navigation independently of graphics. Map IDs 1 and 4 come from SA2ServerDev, and the other numbers are local. The default service runs team deathmatch. The opt-in B1 service supports the 3Supply round preset. B2 extends that preset to all seven maps with sites. A room keeps its map until the last human leaves. A request for the wrong map returns the current map number, and the client reports which map to select.

The family field accepts −1 for auto assignment or a zero-based index in the catalog. The server honors the preferred team and model when this maintains team balance. Two friends preferring the same team will be placed on opposite teams. A client missing a remote model falls back to that team's default. Each snapshot ends a pawn record with its family, weapon, draw timer, heavy attack and empty reload flags. Button mask bits 9–10 select a slot (0 retains the current weapon), and bit 11 requests a secondary attack. The kill event includes the weapon, victim ID and impact direction for [local death physics](ragdoll-rig.md). See the [loadout notes](loadout.md) and [sidearm animations](sidearms.md).

In team matches, reaching the goal freezes both team scores until the next round. A grenade can still award multiple personal kills, including any beyond the goal. This follows `SA2TeamGame.ScoreKill` lines 295–332 and the goal state checks at lines 742–781 (SA-14281). For simultaneous explosions the server resolves grenades in launch order.

Before entering a match, `CQ_RoomList <code>` looks up a specific room. Its response contains the map, team scores, goal and roster, with a negative result for a locked room and zero for an empty room. The lobby uses this to select the existing map. The client never receives a directory of private room codes. `CQ_Chat` (SA2Server line 697) accepts a short printable ASCII message. The server attaches the display name and broadcasts `SN_Chat` only to that match. Chat is ephemeral and supports three messages per player per server second.

## Master directory

A lobby connection sends `SA2R4 <name>` then `CQ_ListRooms`. The server replies with `SA_ListRooms <count>` followed by one group per room. Each group contains room ID, public name, map ID, human count, bot count, red score, blue score, target and status (0 waiting, 1 playing, 2 results). A count of −1 indicates a locked master. The UI refreshes every eight seconds and allows a manual refresh.

Selecting a public room sends `CQ_JoinRoom <id> <family>` on the game connection. The master looks up the active room by ID without creating a new one. Closed rooms return a failure. The named creation and private room flows still use the create/reserve reply before joining. `CQ_RoomList <name>` returns the named roster. No roster, code or direct public join is available on a locked server without the matching code.

### R1 room rotation

In the supplied SA2Game scripts, `SA2GFxLobby_WaitingRoom.TryChangeRoomOption` passes a map ID to `CQ_ModifyRoom`. `SA2ServerImp.SN_ModifyRoom` updates the lobby and `SA2RoomSystem.UpdateRoomOption` refreshes map data. Automatic playlists and the following transport are extensions of this project. The scripts alone establish no automatic rotation policy.

When the welcome advertises R1, send `CQ_R1 <loaded-map> [ordered map IDs]` before creating or joining a room. Directory requests use `CQ_R1 0`. Omitting the list creates a fixed room. A playlist starts with the loaded map, contains two or more unique installed map IDs and is set when the room is created. Bomb playlists require B2 and objectives on every map. Older clients only see fixed rooms. A stale directory join fails if its loaded map differs from the current map.

After the final intermission, `SN_EndBattle` precedes `SN_ModifyRoom <next-map>`. The server keeps the room ID, captain, human IDs, teams, characters and loadouts. Both sides discard transient match state. Each client keeps the same transport and sends `CQ_MapLoaded <next-map>` after loading the new scene. The server ignores stale game input while loading, allows 60 seconds of inactivity, then supplies the new site brushes for Bomb Mission and repeats `SA_JoinRoom` to resume normal readiness. The next battle gets a new serial.

### Primary rifle selection

A client choosing the AK47 sends `CQ_Primary AK47` after its greeting and before creating or joining a room. The server accepts M4A1, AK47 or M16 outside a room. M4A1 remains the default. Leaving clears the choice. Slot zero remains the primary slot.

Servers advertising `M16` accept `CQ_M16` to enable the optional `M16 <mask>` after the AK mask and before SP1. It uses the same row order and timer conversion as AK. Send it before battle readiness for the first snapshot. Select with `CQ_Primary M16`. Older peers see M4A1 instead.

Snapshots with at least one AK47 include a trailing `AK <mask>` after the pawn rows. Bit zero refers to the first row. The bit stays set when that player switches to a sidearm or knife. For active AK47s the wire encodes the remaining draw and reload times as equivalent M4A1 times so older SA2R4 clients can animate them. New clients restore the AK47 durations before playing the animations. Damage, weapon timing and spread are determined on the server.

### Owner crosshair correction

A server advertising `W <id> SP1` accepts `CQ_Spread` once the connection has a name. The request enables a private suffix on periodic snapshots, following the optional AK bitmask. The suffix `SP1 <movement> <firing> <fired> <jumped>` contains two spread values and two Boolean flags for the receiving player. The server updates spread before firing, so the final shot in a tick can leave an impulse pending for the next tick. The client replays pending movement inputs and preserves the confirmed firing value and impulse. The initial ready snapshot and snapshots for clients that skip negotiation retain the old layout. On servers without SP1 the client uses the local shot counter fallback.

### G400 match extension

Servers advertise `G4` in the welcome line. A client requesting `CQ_G400` can set input bit 8192 to select the grenade, then press and release Fire. The three regular weapon slots keep their existing numbers and ammo. Before pin pull, dropping the selection bit cancels the selection. After the throw animation finishes the previous gun draws again.

* `G4 <tick> <player-count>` precedes each periodic snapshot for subscribed clients. Each player contributes ID, availability, hand stage and stage ticks. Stage ticks start at zero on entry to each action. Stage −1 means not equipped, then 0–4 mean selecting, ready, pulling, held and throwing. A projectile count follows, then owner ID, age in ticks, position XYZ and velocity XYZ for each projectile.
* `G4E <tick> <kind> <owner> <victim> <x> <y> <z>` reports throw, bounce, explosion, damage or kill as kinds 0–4 respectively. Victim is zero for the first three. Each event batch is followed by a G4 update for that same tick, including between periodic snapshots. Older clients receive health, deaths and scores in ordinary snapshots but lack grenade effects and grenade kill notices.

## Skeletal damage detection

The server includes `HN1` in its welcome only when both skeletal damage tables are loaded. No client opt-in is required. Damage and impact positions use the existing hit event format.

When the welcome advertises `VT1`, a client can append `VT1 <tick>` to a Fire input. The tick is the last displayed estimate of remote match time, rounded to the nearest simulation step. Remote time follows the same interpolation curve as the displayed positions. The server checks firearm rays against its own recorded positions and skeletal centers for that tick, up to 12 simulation steps (200 ms) old. It ignores times beyond the latest snapshot sent to that peer. Missing history, old inputs and peers without the extension use current poses. Spawn clears pose history. Current health, teams, protection, ammo, fire timers, map collision and damage remain authoritative. Projectiles and melee use their normal simulation.

The replacement server sends `SN_Landing <player> <level>` once on a dry landing from at least 310 units. Level 1 triggers the camera and normal damage feedback. Level 2 adds a local fall voice in place of pain. Level 3 makes that voice audible to nearby players. Older clients ignore this notification.

A server advertising `BW1` accepts `CQ_BulletWhip`. It sends that listener `SN_BulletWhip x y z` for an unobstructed enemy shot passing within 100 units of the listener. The vector is the offset from the listener's ear to the closest point on the ray. The server uses the firing tick's spread direction. It sends no shooter position or identity. Clients without the flyby bank skip the request.

The optional `BI1` capability enables `CQ_BulletImpact`. For each firearm shot that hits world geometry first, listeners within 350 units receive `SN_BulletImpact x y z dx dy dz distance`. The position and unit vector include server-side spread. A pawn blocking the shot suppresses this world sound even when protected. An opted-in client disables its old aim-based impact prediction. Older clients retain it.

Servers advertising `BD1` also accept `CQ_BulletDecal`. When both BI1 and BD1 are requested, existing SN_BulletImpact messages reach observers within 4,000 units for hits with travel under 4,000 units. Older BI1 listeners retain the 350-unit audio radius. This extension does not change damage or penetration.

Servers advertising `KI1` accept `CQ_KnifeImpact` independently of BI1. A melee contact with scenery sends `SN_KnifeImpact x y z dx dy dz distance swing owner` within 350 units, extended to 4,000 with BD1. Swing 0 and 1 are the two normal contacts and 2 is the heavy attack. Owner is the attacking player ID. A pawn hit on any of the four trace rays suppresses the scenery event.

`WP1` in the welcome line indicates that the server loaded cover tables for every available arena. Clients need no new request. BI1 listeners receive the entry points of penetrated components in shot order, followed by any final solid impact. Pawn hits retain the existing hit event.

Servers advertising `KA1` accept `CQ_KillAwards`. Only the killer receives `SN_KillAwards flags` for nonzero descriptions. Flags combine all kills from that simulation tick. Bit zero is Wall Shot. Bits 1 through 15 use the original HUD PlayIndex values in `server/awards.hpp`. A single description can contain several bits. The client combines nearby messages before choosing a single announcement. Existing H, K and G4E messages are unchanged.

`SR1` supports `CQ_Primary TRG21` before joining and `CQ_SR1` for replication. Snapshots append `SR1 rifleMask lowMask highMask` after the other rifle masks and before SP1. Each mask uses the sorted pawn row order. Low and high are disjoint subsets of rifleMask. A right-click press cycles the requested zoom through 20°, 7° and off. The server clears active zoom during the bolt cycle and reload, then restores the requested setting. Clients without SR1 receive the standard primary slot and scaled timers.

### HS1 radio gestures

A client with gesture files sends `CQ_HS1` when the welcome lists `HS1`. Active gestures add `HS1 mask` after the loadout extensions and before SP1 in periodic snapshots. Each set bit, in player row order, adds a clip index from 0 to 59 and an elapsed tick count from 0 to 97. An omitted bit clears that player's signal. Both teams see these poses. Only teammates receive the radio command in `SN_Radio`.

### Bomb-mode placement checks

Run `make check-bomb-sites` with the extracted game and generated map collision. This builds private site tables in `build/objectives`. The local server loads them with the optional objective switch below. The Fly image includes all seven nonempty multiplayer site tables.

* SA2ServerDev lines 194–201 set map 4 to a target of five rounds and 140 seconds. The 3Supply LD exports 715 and 716 define B and A. A has two convex boxes, including a narrow extension shared by ASupply. The exporter rejects hulls without all eight axis-aligned corners. Site presence does not establish which game modes a map supported.
* Engine.u Volume line 44 checks the actor center. The simulation adds half the current pawn height to the foot position. [UE3 AVolume::Encompasses](https://github.com/CodeRedModding/UnrealEngine3/blob/601d6a1f50a0a4a67e3ee0c352333783408d1ba7/Development/Src/Engine/Src/UnPhysic.cpp#L2674-L2695) uses a brush point check. The simulation uses the transformed convex bounds, so exact boundary behavior remains unverified.
* SA2WeapC4 lines 98–208 and 232–250 check the planter's site and average the three nearest hits from a 25 × 19 grid. The range is 100 units in SA2Game.u export 36203. The simulation uses the existing static collision boxes and eye origin. The three contact normals determine the surface orientation. Pawn occlusion, bot aiming and planting animations remain outstanding.
* The supplied tables yield 953 navigation points inside nine sites with a downward crouched placement. Duo A has no such node. A central blocker extends above the brush. A floor check at (340, −2050, 784.9) succeeds on its narrow eastern edge. Bot access there is unverified.

### Bomb round simulation

The offline round test uses the generated 3Supply collision and both objective sites. SA2WeapC4 lines 326–412 require a stationary walking pawn, a valid site and a center trace shorter than 100 units. Completing the held action performs the placement grid check. The two weapon packages set TakePinOutAnimData.Duration to seven seconds for Base and five for Techkit. SA2Game.u export 36276 gives the planted objective a 40-second timer.

SA2TeamBombGamePlayerController lines 117–188 check a 100-unit view trace and apply a quarter-second server allowance. The simulation uses 405 ticks for standard defusing and 285 for Techkit or the no-kit fallback. It approximates the two hidden defuse meshes with scaled oriented bounds and checks static occlusion. The package test reads the actual mesh bounds and kit defaults.

SA2TeamBombGameNoServer lines 284–334 and 382–413 supply the elimination and timeout rules. Blue wins simultaneous elimination before planting, red wins afterward. A solo human skips the pre-plant elimination check. The simulation allows the last round tick to complete a plant, replaces the round deadline with the fuse, and resolves fuse expiration before same-tick defusing. These edge orderings are implementation choices. Kit selection, character actions and objective effects remain incomplete.

### B1 and B2 objective rooms

Run `build/sa2-server --assets build/assets --bomb-sites build/objectives` after `make check-bomb-sites`. This adds B1 and B2 to the welcome. The hosted image enables this switch and keeps deathmatch as the default. The following messages are extensions of the replacement protocol.

* Send `CQ_Bomb1 1` before browsing or reserving to select objective rooms, or `CQ_Bomb1 0` for team deathmatch. Room names remain globally unique. B1 restricts discovery and entry to map 4. With B2 advertised, send `CQ_Bomb1 2` for all seven maps. Each join returns one `SN_BombSite site minX minY minZ maxX maxY maxZ` per brush. The HUD places a marker over the largest brush for each site and checks the pawn center against every brush.
* WorldInfo.DefaultGameType in the original persistent levels selects SA2TeamBombGame for 3Supply, ASupply and Waterfall. Support for Duo, Mansion, RadarSite and Salvatore is inferred from their site brushes. We use 3Supply round settings across the set. The room accepts human players before battle and waits for all participants to load. The start notice identifies SA2Game.SA2TeamBombGame, goal 5 and time 140.
* Hold bit 16384 in the normal input to attempt planting as red or defusing as blue. Players have standard kits. Objective use suppresses gunfire while handling the objective. The server checks placement and aim. Kills count toward personal statistics. Dead players wait for the next round.
* Each periodic snapshot is preceded by `B1 tick round remaining fuse site x y z planter defuser result pause progress`. Durations are ticks at 60 Hz. Site 0 is A, 1 is B and 2 means no plant. Positions use world coordinates. Actor IDs default to −1. Result values 0–5 mean playing, red elimination win, blue elimination win, timeout, explosion and defuse. Progress is private to the receiving player. The room broadcasts `SN_DefuseStart id` and `SN_DefuseStop id` when a defender begins or stops a validated action. Clients use these transitions for positional audio.
* SA2ServerImp lines 580–601 compare each team's accumulated wins plus draws to the target. The current simulation has decisive rounds only. The first team to five wins ends the series. The three-second round pause, six-second final result, disabled spawn protection and no mid-match joining are reconstruction choices. Both teams must be present to start. Following SA2ServerImp lines 598–610, an empty team ends the series even below the target. Dead and loading players still count as team members. We preserve the score, cancel any active objective and reopen the room after the result screen. The original forfeit scoring and minimum player threshold are unknown. Halftime switching remains unimplemented.
* A successful plant broadcasts one `SN_BombPose ax ay az sx sy sz nx ny nz` with the forward, side and surface normal unit vectors. The client uses these as local X, Y and Z at the position in B1. Missing pose or model data leaves the site marker visible. The timer uses B1 fuse ticks with up to 50 ms of visual interpolation.

### ADS1 optional sight

After joining a server advertising ADS1, a client with the M4A1 sight sends `CQ_ADS1 mode` once and on change. Modes 0, 1 and 2 mean stock, mounted and aiming. Opted-in clients receive `ADS1 mountedMask aimingMask` before HS1 in periodic snapshots when at least one M4A1 has a sight. Bit order follows the pawn rows. The server excludes other primaries and suppresses aim for dead, switching, reloading and grenade-handling players. This is presentation state only. Spectators see the replicated aim endpoint without the local easing curve.

### Public lobby and CM901

An unlocked server advertises `LC1`. A separate menu connection sends `CQ_Lobby` after the greeting and every three seconds to refresh `SA_Lobby <online>`. The count covers connected subscribers only. Chat connections cannot join games. The server accepts up to 32 subscribers, leaving capacity for directory queries and matches. A full subscription returns `SA_LobbyFull`. Locked servers omit LC1 and reject subscriptions.

`CQ_LobbyChat <message>` broadcasts `SN_LobbyChat <name> <message>` only to these subscribers, including the sender. The name comes from the connection's greeting. It is a display name without account verification. Text uses the same 96 printable ASCII characters as match chat. Each subscriber starts with three messages and recovers one per second up to three. The server replies `SA_LobbySlow` on excess sends. It stores no scrollback. Clients retain up to 80 entries locally.

A client with the CM901 files sends `CQ_CM1` when the server advertises `CM1`. It can then choose `CQ_Primary CM901` before joining. `CM1 <mask>` follows MP5 and precedes PT1 in opted-in snapshots. Each bit represents a primary rifle, so it cannot overlap another primary mask. Older installations see the standard rifle with scaled reload and equip timers. ADS1 carries the CM901 reflex position. The server applies the aimed spread only while the rifle is raised and ready.

### WX1 equipment and combat feedback

Send `CQ_WX1` after an advertising welcome to receive the expanded loadout. Choose `CQ_Primary <name>` and `CQ_Melee <name>` before room entry. The optional WX1 suffix follows PT1 and precedes ADS1. Each player has one integer in snapshot order. Bits 0–3 select a one-based primary index in `primaries`, bits 4–5 select `blades`, and zero retains the original slot. Bits 6–7 hold the extended rifle's zoom, bit 8 records whether the last shot was scoped and bits 9–10 hold the shotgun reload phase (insert, open, close). The server normalizes primary draw and reload timers to the M4A1 durations for older clients.

A located H event now ends with health lost after armor and a zero-based hit node (-1 for coarse geometry). The original event reader ignores trailing fields. WX1 clients also receive health lost and the launcher flag at the end of G4E, plus an optional RX flight mask on G4. Grenades and rockets share the explosion presentation. Rockets fly straight and detonate on contact or after two seconds. The precise original rocket damage modifiers remain unverified.
