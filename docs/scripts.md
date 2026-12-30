# What the SA2 scripts can run

The client contains an offline scenario, match logic and explicit host and join travel commands. The strongest candidate for a standalone game is `Final_F5min_P`. Its map points to a scenario class and embeds a starting loadout. These observations come from serialized data in the supplied build. They do not establish that the shipping executable reaches Unreal startup or accepts a map argument.

## Inspect the evidence

After [extracting the client](archives.md), run these read-only queries from the project root. The first prints the descendants of `Engine.GameInfo` from the manifest. Class names can be repeated. Omitting both line filters prints the export index, offset, size and line count.

```sh
python3 tools/scripts.py --modes
python3 tools/scripts.py --class SA2RoomSystem --lines 354:409
python3 tools/scripts.py --class SA2Game --find 'NumPlay|QuickStart|AddInitialBots'
python3 tools/scripts.py --class SA2TeamGameNoServer --lines 177:185
python3 tools/scripts.py work/SuddenAttack2/SA2Game/Script/Engine.u --class GameInfo --lines 663:698
```

`tools/scripts.py` uses the signed package references in `tools/level.py` to resolve each `TextBuffer` to its declaring class. It checks the property terminator and serialized string length. The shipped buffers are editor text, which may differ from the running bytecode. The optional `--cpp` view covers embedded snippets only. Native implementations such as the lobby transport remain outside this view.

The reader successfully traversed 2,746 ScriptText exports and 1,490 CppText exports in 16 UE3 packages with version 870/109. The separate `OnlineSubsystemPC.u` has version 868/103 and is excluded. Of these exports, 856 scripts and 121 C++ snippets came from `SA2Game.u`. Line references below use the tool's 1-based numbering. [Archive evidence](archives.md) covers the supplied containers. The following content hashes identify the local files inspected directly.

| File | SHA-256 |
| --- | --- |
| `Manifest.txt` | `507049b55141dea2711a982470d65cfa090b695478aad075634e2cd045f9294b` |
| `SA2Game.u` | `96b93dc4eb179c84b8f41ab961a125440b82e121ecedf22c74b23c09992b932e` |
| `Engine.u` | `56ccffd8e3b5de2642f703b6eb901a52ce82438cd4f6fb92667b3df698bf0946` |
| `Final_F5min_P.umap` | `63b49bad0ab465b38134d99c6467b6572b2def48cbc1befd3c4fdd9c1195fe35` |
| `SA2Weapon_M4A1.upk` | `18018434b6e81e3411e203b7571013d24347ee2d227a5f93b6ef91b55cf55427` |
| `First5Min_AI.upk` | `4bdeed7bda4fa1b6bec59c5579d5bf5c27f9028491829f47f18d83ec8233ae37` |

## Standalone play and matches

`Manifest.txt` lines 203–221 place 18 classes under `GameInfo`. The following map URLs are test candidates built from the client data. Treat each as a single argument.

| Purpose | Candidate URL |
| --- | --- |
| First Five Minutes scenario | `Final_F5min_P?game=SA2Game.SA2ScenarioGame?GameDifficulty=11?NumPlay=1?QuickStart=1` |
| Solo Warehouse exploration | `Final_WareHouse_P?game=SA2Game.SA2TeamGameNoServer?NumPlay=1?QuickStart=1` |
| Warehouse with bot fill | `Final_WareHouse_P?game=SA2Game.SA2TeamGame?NumPlay=4?QuickStart=1` |
| Bomb mode | `Final_3Supply_P?game=SA2Game.SA2TeamBombGameNoServer?NumPlay=1?PlayersMustBeReady=false` |

* **Scenario** — `Final_F5min_P.umap` export 39 has `WorldInfo.DefaultGameType = SA2Game.SA2ScenarioGame` and `MyMapInfo` pointing to export 29. Its `DefaultInventoryNames` points to export 28 with three inventory entries. `SA2ScenarioGame` #39353 lines 39–60 read this loadout and lines 397–410 implement quick start. The map references the M4A1, Gurkha and USP45.
* **Match start** — `SA2Game` #38971 lines 216–232 handle the game override. Lines 647–685 clamp `NumPlay` to 1–32, use `MinNetPlayers` as its fallback and accept any nonempty `QuickStart` value as true. Omit that argument to leave the default intact. Lines 1432–1448 start a standalone game with a requested population of one immediately. Useful log markers include `SA2Game.PostBeginPlay()` and `START MATCH` at lines 166 and 1298.
* **Bots** — `SA2Game` lines 1070–1196 and 1352–1359 fill the total population, subject to game state. Dedicated mode returns false from `NeedPlayers`. The `VsBots` ratio is only parsed in non-standalone team games. `SA2TeamGameNoServer` #39488 lines 102–118 support starting alone but lines 177–185 disable normal end checks and return no bot from `AddBot`. Ordinary `SA2TeamGame` #39486 has team selection for bots at lines 57–109 and offline character fallbacks at lines 258–280. Whether the Warehouse bot sublevel initializes in that mode requires a live test.
* **Bomb mode** — `SA2TeamBombGameNoServer` #39479 lines 5–87 use their own pending-match countdown and disconnected bot check. `Final_3Supply_P` and `Final_ASupply_P` default to the standard `SA2TeamBombGame`. The proposed offline class is an explicit override.
* **Loadout** — `SA2Game` lines 584–592 and 984–1004 can fall back to a newly constructed `SA2GameInventoryNames`. The default object #16106 holds 37 slots including five flagged for startup, AK47, DEAGLE, AXE, COMBATKNIFE and G400. `SA2GameInventoryNames` #39034 lines 78–102 read those flags.

## Network boundaries

The following are **in-game travel strings** assembled in `SA2RoomSystem` #39348 lines 271–409. The game supplies a map, game class, host address and room metadata before travel. Angle brackets denote fields.

```text
start <map>?listen=true?game=<mode>?map=<map>?battleid=<id>?ClanBattle=<0-or-1>?goalscore=<goal>?RoomType=<type>?GameDifficulty=<difficulty>
start <host:port>?game=<mode>?map=<map>?battleid=<id>?ClanBattle=<0-or-1>?RoomType=<type>
start <map>?game=<mode>?GameDifficulty=<difficulty>
```

The survival client omits the map option. Host difficulty is the AI grade times 11, and campaign difficulty is the scenario level times 11. `SA2TrackBotCommanderSystem` #39498 lines 76–86 distinguish easy (up to 10), normal (11) and hard (above 11). Engine `GameInfo` #26820 lines 663–698 read `Name`, `Team` and `GameDifficulty`. SA2 can derive the player name, team, time limit and capacity from room state instead, as seen in `SA2Game` lines 802–878.

`SA2GameRoot` #39044 lines 69–159 initialize XML data, equipment, rooms, the `SA2ServerImp` client, chat, buffs and lobby systems. `SA2Server` #39428 lines 5–62 declare network config fields and native first-lobby overrides. Lines 142–166 defer initialization and connection to native code. The normal lobby #39237 lines 59–93 opens lobby and messenger connections and initializes streaming. The dedicated lobby #39238 lines 27–33 also connects to the lobby. `SA2Game` lines 138–159 validate the battle ID when connected. These findings establish distinct responsibilities for the lobby service and the actual match host. They leave the lobby frame format and a full stock-client handshake unresolved.

## Tuning recovered from assets

The base rifle is export 127 in `SA2Weapon_M4A1.upk`. The campaign weapon is export 360 in `First5Min_AI.upk`. These are separate serialized archetypes.

| Property | Base M4A1 | Campaign M4A1C3_PLAYER |
| --- | ---: | ---: |
| Primary raw hit damage | 71 | 71 |
| Loaded magazine | 30 | 30 |
| AmmoCount | 120 | 999999, infinite enabled |
| MaxAmmoCount | 180 | 999999 |
| Primary fire interval at default multiplier | 0.10805 s | 0.108 s |
| Reload duration, both variants | 2.916 s | 2.916 s |
| Range in game units | 7600 | 7600 |
| Weight | 245 | 245 |

`SA2Weapon` #39545 lines 591–605 subtract the loaded magazine from maximum capacity on refill, yielding 150 reserve rounds for the base M4A1. Lines 857–860 multiply the fire animation duration by the pawn's default multiplier of 1. Lines 2626–2633 select the second reload animation when empty. The separately serialized shop rating `PerformanceDamage` is 36. The hit calculation at lines 2913–2924 starts with `InstantHitDamage`, then applies range and pawn logic.

`SA2Pawn` #39304 lines 4912–4974 apply a random factor from 0.8 to 1.2 and body location weighting. `SA2DamageWeightTables.upk` export 3, `DWT_Male`, assigns head 2.1, torso 1, upper arm 0.8, hip 0.4, knee and forearm 0.3, hand and foot 0.2. Lines 2222–2261 absorb 60–70% of eligible hits while armor remains, capped at 100 per hit. Damage varies by the target and active rules.

`Default__SA2Pawn` #4716 has ground speed 330, air speed 440, acceleration 3000, jump velocity 566, air control 0, maximum fall speed 2000, crouched speed ratio 0.43, crouch half-height 54, crouch radius 24, base eye height 44 above center and starting armor 100. The standing cylinder inherits half-height 64 and radius 24 through SA2Game #12436, UDKBase #847, GameFramework #1294 and Engine #17274. The standing eye is therefore 108 units above the floor.

`SA2ScenarioPawn` line 7 declares `SprintPct` as configuration. `SA2ScenarioGame` lines 517–524 allow positive configured speed and acceleration overrides. Engine `WorldInfo` lines 137–139 and 1018 take gravity from configuration, a level override or native state. The Warehouse and First Five Minutes persistent maps contain no explicit gravity override. No loose INI file was present, so the effective sprint multiplier and gravity remain unknown.

## Local sound effects

The [sound notes](audio.md) describe the stereo mixer, room music, character sounds, weapon layers, and world emitters. The reload uses the four events from `Anim_PC_FP_M4A1.upk` export 100 at 0, 1.75, 2.7 and 3.325 seconds, rescaled from the 3.63333-second animation to the 2.916-second weapon duration. The extractor leaves the original packages unchanged.

## Bomb Mission spectators

In the supplied SA2Game.u, SA2TeamBombGame.CanSpectate (253–270) rejects fake players and restricts normal players to teammates. SA2SpectatorPlayerController initializes the next target with the first configured mode (159–163). Its serialized SpectatorModeInfo starts with FirstPersonCam. The four-second delay comes from lines 323–326. StartFire in Dead skips the delay (386–399). In Spectating the two fire bindings select next and previous (683–723).

The replacement client selects living teammates in player ID order from authoritative snapshots. It follows their interpolated pose and weapon state. A disconnect selects the next eligible teammate immediately. A watched death starts a skippable camera transition first. The original free camera fallback and exact target ordering are unresolved. The server still sends all player snapshots, so the teammate restriction is enforced by the client UI only.

## Death camera

SA2PlayerController.ClientSetKiller (1342–1361) selects the grenade launch position, a dedicated fall response or the killer’s eye position. SA2SpectatorPlayerController (67–80, 460–476) forwards the cause to players watching the victim and selects DeathCam. We use the last rendered viewpoint, the latest known shooter pose and the G400 throw event position. Network timing can shift these points.

SA2DeathCameraWork (28–64, 109–180) traces backward, scales movement time by distance, interpolates the shortest rotation and stays put without a cause. Core.u Object (811–814) defines ease-out as the normalized time raised to the reciprocal exponent. We trace static collision with three units of clearance. The supplied archives lack Camera.ini. The 180-unit retreat, 400 units per second, exponent two, 0.3-second turn, −0.43 radian fall pitch and 0.4-second fall turn are estimates. The watched-death hold uses the three-second DEATH_CAM_MOVABLE_TIME constant as an approximation for the missing ResetViewPlayerTime setting. Manual camera motion after the turn is unresolved.

Bomb Mission keeps its server respawn countdown frozen. For animation the client measures elapsed time from the first dead snapshot, allowing the authored headshot sequence to hand off to the ragdoll even while respawning is disabled.
