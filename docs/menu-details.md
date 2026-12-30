# Match menus and respawn HUD

The original Esc menu has **six text buttons and no visible key legends**. A dead player can see two contextual keys outside that menu. One opens weapon replacement and the other requests a quick respawn when available. Both labels follow the active [control bindings](controls-evidence.md).

## Reproduce the extraction

With a [local game directory](archives.md) available, run these commands from the project root with Python and Pillow available.

```sh
python3 tools/menu_details.py
python3 tools/scripts.py --class SA2NormalGameGFxHUD --lines 26:72
python3 tools/scripts.py --class SA2GFxHUD --lines 346:430
python3 tools/scripts.py --class SA2GFxHUD_Menu --lines 470:535
python3 tools/scripts.py --class SA2GFxHUD_ReplaceWeapon --lines 205:345
python3 tools/scripts.py --class SA2GFxHUD_RespawnGauge --lines 57:174
python3 tools/scripts.py --class SA2GFxHUD_KillDeathMark --lines 22:92
```

The exporter reads the local `SA2Game/Content/SA-RE/UI` packages and writes separate [RGBA files](ui.md) to `build/assets/menu-details`. Use `--content` for the source Content directory and `--output` for the destination. It exports static layers from the supplied movies. Button text, key labels, timings and user data are separate. The extraction does not run ActionScript. Most placement values below come from nested PlaceObject records. A few subpixel positions and scaling grids are rounded when flattening the original artwork.

Coordinates assume 1920×1080 with the origin at top left. `SA2GFxHUD_Movie` line 39 applies its default scale mode, `SM_ShowAll` at export 16745. Positions below assume centered placement of the narrower notification and respawn stages. The original game was not run to verify the final layout at other aspect ratios.

## Esc

`SA2HUD.upk` export 66 is `SA2HUD_Menu`. Root sprite 52 sits at (633,369) with a scale of approximately 1.0653 horizontally and 1.0651 vertically. `esc-bg` includes the horizontal bands, separators and two icons. Draw the 1920×337 layer at (0,330). The viewport outside the bands remains visible. The 461×36 hit areas start at X 732. The text is centered at about X 962 in 21 px bold. The idle state has no visible button backplate.

| Y | Instance | English label | Action |
| ---: | --- | --- | --- |
| 331 | btn_00 | Report | ReportTarget |
| 370 | btn_01 | Replace weapon | ReplaceWeapon, enabled conditionally |
| 408 | btn_05 | Options | ChangeOption |
| 447 | btn_03 | Macro settings | Disabled, empty action |
| 485 | btn_06 | Leave game | ExitGame, opens confirmation |
| 523 | btn_07 | Return to game | ResumeGame |

The order comes from sprite 52. ActionScript method 656 associates the instances with actions. Methods 815–820 set their labels, focus and enabled state. Only five rows have click handlers. `SA2GFxHUD_Menu` lines 527–535 independently enumerate the actions. The GM kick control is hidden by default. Lines 133–135 refresh the weapon button's availability every tick.

Normal labels use `#c1c3c4`. Hover uses `esc-hover` and `#333333` text. Leave uses `#888b8c`, then `esc-leave-hover` and `#cccccc` text. Disabled text uses `#3f454b`. The hover art is the expanded state at frame 14. At 24 fps the animation starts at frame 11 with a partially transparent center strip.

| Control | Label | Track | Number | Range |
| --- | --- | --- | --- | --- |
| Brightness | (762,589) | (888,593) | (1162,587) | 0–100 |
| Mouse sensitivity | (762,635) | (888,638) | (1162,633) | 1–100 |

Use `esc-track` at 254×11, `esc-fill` at (1,2) within it and a 27×27 `esc-thumb`. The label is gray `#b3b3b3` and the value is gold `#ffc926`. Methods 812–814 configure live dragging. The master volume control also has a 0–100 range. Its placed background, slider and icon have zero alpha, and the text colors of fields 37 and 38 likewise have zero alpha. The script can update master volume despite its invisibility in this movie.

### Input and confirmation

`SA2GFxHUD` lines 354–430 check Escape in order. It closes weapon replacement, closes radio, cancels chat input, cancels the leave prompt or toggles the menu. Enter on the menu opens the leave prompt, and Enter again confirms. Neither key needs a printed legend. The scoreboard command is ignored during chat and while the menu is open. Opening the menu controls the cursor and disables normal player input. The script does not pause server time.

`SA2GFxHUD_Menu` lines 448–513 and 757–779 close the menu before opening report, replacement or options. Exit leaves it visible under a black 50% dim layer. Sprite 60 uses the 600×376 `esc-dialog` at (660,352) with a title centered near (960,394), a message starting at Y 497 and a close control at (1210,382). Use the 17×20 `close`, `close-hover` and `close-down` images from `SA2Shared` sprite 288. Use the existing [menu](menu.md) OK and cancel controls at (734,638) and (978,638). Close and Cancel dismiss the prompt. OK calls `PC.ExitRoom()`. The regular frame mentions a penalty for leaving during play. This is original dialog copy and does not establish a penalty in the compatibility server. The alternate prologue frame asks only whether to exit.

## Weapon replacement

The original control is Combat 15. `SA2OptionDataSystem` lines 453–462 resolve the current key name. `SA2PlayerController` comments at 2355, 2566 and 2570 call this the N-key mode. `SA2HUD_ReplaceWeapon` export 72 uses ten N characters to size text field 5 before replacing it. Together these support **N** as an initial binding. The profile may override it.

The player controller starts the interval at the pawn's location at respawn and at round start. See `SA2PlayerController` lines 2510–2585 and 4511 and `SA2TeamGame` line 545. Eligibility while alive checks both elapsed real time and three-dimensional distance using inclusive upper bounds. Death and spectating bypass the test. The HUD suppresses the list in observer mode. The two `config float` settings `SA2ReplaceWeaponModeTime` and `SA2ReplaceWeaponModeRadius` lack values in the supplied default player controller export 6183. The number 10 in movie text field 4 is a preview value. An exact timer and radius remain unverified.

* **Closed.** Root sprite 39 is at (1544.95,585). Sprite 10 at local (0,301) displays the key and remaining time. With a 30 px key, place `replace-key` at (1659,888) and the underline `replace-line` at (1659,915) scaled to 261×5. The key's right edge stays at X 1689. The line ends at X 1920. Both expand left by the change in measured text width. The label starts at (1697,891). The right-aligned time ends near (1845,889). It shows a dash without a pawn, otherwise the integer remaining seconds plus one.
* **Open.** Sprite 35 puts `replace-list` at (1663,615). It contains ten text-only slots. Their Y positions relative to the sprite at Y 614 are 3, 30, 57, 83.5, 110.5, 137.5, 164.5, 191.5, 218.5 and 245. Draw names starting at X 1695, four pixels below each row origin, in 16 px Agency. `replace-selected` is a raster approximation of the original outlined shape 24 with its original check mark. Draw it at X 1665, one pixel above the origin. The open state hides the closed prompt and captures the number keys in order 1–9, then 0. See `SA2GFxHUD_ReplaceWeapon` lines 105–190.
* **Selection.** Lines 241–328 query player inventory and equipment. The M4A1, USP45 and Gurkha in slots 1–3 are a compatibility choice based on their [weapon groups](loadout.md). Real slot positions came from player inventory. Lines 394–452 switch directly to the category of an already equipped weapon. Other items request replacement. Controller export 6183 has `PointToUseReplaceWeapon = 50`, also shown by the open list's message. The amount is for replacement. A category switch does not itself request a purchase.

## Death, kills and respawn

Normal play registers the kill/death mark, respawn gauge, weapon replacement and spectator bar in `SA2NormalGameGFxHUD` lines 26–54. Lines 66–71 add picture-in-picture specifically for team bomb matches. This evidence does not establish a picture-in-picture killcam in team deathmatch.

`SA2HUD_KillDeathMark` export 62 is 550×1080 at 32 fps. The original script starts both animations on frame 2 and only shows one at a time. The movie hides the death and kill marks on frames 43 and 46. These are the settled positions after the short entry animation.

| Layer | Death | Kill |
| --- | --- | --- |
| Backplate | `death` at (771,331), 386×58, 70% | `killed` at (838,354), 342×43, 80% |
| Flash | — | `killed-flash` at (838,348), 140×53 |
| Text | Death by, 28 px `#a6df72` at (810,341) | Killed, 25 px `#ffe2d4` at (847,359) |
| Grade | (915,339), 42×42 | (917,356), 38×38 |
| Name | Killer at (969,347), frame 10 | Victim at (967,363), frame 8 |

Nickname text is 22 px `#e5e5e5`. Grade sprite 142 supplies `grade-00` through `grade-67`. The game chooses the frame from the player's visual level plus one. A local player without the original profile has no verified historical grade.

`SA2HUD_RespawnGauge` export 73 has a 600×1080 stage. Sprite 43 starts at (53,662) and positions the gauge at local Y 62. `SA2GFxHUD_RespawnGauge` lines 57–151 hide it when alive or after the effective respawn delay. The original progress index is the floor of 100 times elapsed real seconds divided by the default respawn delay. Through 10% the inner bar stays hidden. Later progress selects frame index minus ten in one of two 89-frame clips.

| Layer | Quick respawn available | Locked |
| --- | --- | --- |
| Header | RESPAWN in 35 px `#66ff00` near (960,740) | Same title in `#eba48e` |
| Track | `respawn-bg` at (701,790), 520×24 | `respawn-bg-locked` at (710,790), 502×24 |
| Fill | `respawn-bar` at (704,793), up to 516×19 | `respawn-bar-locked` at (713,793), up to 498×19 |

Both source timelines include an invulnerability notice at Y 818 naming three seconds. During the lockout, blocked, insufficient-point and clan states choose different messages with `respawn-warning`. An available quick respawn shows `respawn-key` with its right edge at X 913 near Y 856, followed by the instant respawn label at X 915. The key text is 26 px `#30ff74`. `UpdateRespawnKey` at lines 154–168 calls `GetDefuseKey`, which resolves Combat 3, the use key. The [tutorial tips](controls-evidence.md) identify E. The original controller's default quick delay is 2 seconds. Its separate minimum respawn delay is 10 seconds. Game modes and buffs can override those fields.

## Options and room dialogs

`SA2OptionCBT` export 2 sprite 59 orders the nine displayed tabs as Quick settings, Field of view, Controls, Gameplay, Graphics, Sound, Community, Video recording and Rating. Their top edges start at (626,259) with 35 px spacing. The content viewer starts at (758,260) and the scrollbar at (1275,260). The controls movie has two selectable profiles. The graphics movie orders its display modes Borderless, Windowed and Fullscreen. Exports named `options-heading`, `options-label`, `options-rule`, `options-slider`, `options-track`, `options-fill`, `options-thumb` and `options-value` are individual static layers from the graphics movie.

Sprite 37 places the 617×336 `options-alert` at (652,349), `options-warning` at (923,376), layered `options-timer` and `options-timer-ring` at (910,469), OK at (735,594), Cancel at (979,594) and close at (1220,378). `SA2OptionDataGraphic` lines 163–169 and `SA2OptionDataSystem` lines 464–474 request a 15-second confirmation for resolution and quick preset changes. ActionScript method 21 calls Cancel on timeout.

`SA2Room` export 1 sprite 470 places the title at (1166,124), close at (1762,104), map mission and name at (927,379) and (926,397), change room settings at (1630,376) and `room-swap` at (1347,442). Player count, time and target round dropdowns are at X 1684 and Y 172, 211 and 250. The existing start, ready, join and new `room-cancel` controls share the action area at (1542,943). The [lobby and inventory notes](inventory.md) cover the main toolbar and item cards.

## Current implementation

The server advertises the two-second quick respawn delay in the success reply. Friends matches waive the currency charge and still respawn automatically after ten seconds. A client connected to an earlier server omits the quick prompt. The match uses the four-second protection default of SA2Game rather than printing the three-second notice from the movie. Weapon replacement uses the three equipped categories, a provisional ten-second window and 200-unit spawn radius, plus the unconditional death window. Report stays disabled because this host has no reporting service. Macro settings are disabled in the movie. Menu and HUD labels are English adaptations.
