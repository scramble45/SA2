# Warehouse HUD and loading art

After [extracting the client](archives.md), run the following from the repository root with Python 3 and Pillow. The first command writes the original game's HUD artwork and font atlas to `build/assets`. The remaining commands show how the game chooses, rotates and populates its HUD.

```sh
python3 tools/ui.py
python3 tools/scripts.py --class SA2GFxHUD_Radar_Minimap --lines 27:76
python3 tools/scripts.py --class SA2GFxHUD_Radar --lines 281:299
python3 tools/scripts.py --class SA2GFxHUD_TopScoreBar --lines 30:95
python3 tools/scripts.py --class SA2GFxHUD_HPAndAmmo --lines 179:201
python3 tools/scripts.py --class SA2GFxHUD_Scoreboard --lines 557:608
```

Use `--content` to select a different `SA2Game/Content` directory and `--output` to change the destination. Each `.rgba` file begins with little-endian unsigned 32-bit width and height, followed by straight-alpha RGBA8 pixels in top-to-bottom row order. Images use the top mip of the local DXT1 or DXT5 texture. The extractor follows the Scaleform movie's `DefineSubImage` records (1008) to external atlas references (1009) in the same package. It reads data directly and leaves the game files untouched.

The coordinates below come from static Scaleform placement records, text fields and [UnrealScript](scripts.md). The source movies use a reference height of 1080. Their widths vary by anchor. Health and ammo panels are flattened approximations of the normal frame, with fractional coordinates rounded to pixels. The tool does not run the original ActionScript or reproduce timeline animation, hinting or every settings variant.

## Radar

SA2GFxHUD_Radar lines 190–208 and 254–279 select up to eight teammate markers. Sprite 106 uses images 98, 100, 102 and 104 for level, above, below and dead. Export 18312 sets the height threshold to 100. We compare the center of the teammate’s collision cylinder with the camera height. Exactly 100 units still counts as level. Death overrides elevation for five seconds (SA2Pawn export 4716) or until respawn. We use the server death countdown because snapshots contain one pawn per player.

SA2GFxHUD_Radar lines 190–206 show radio waves on the teammate marker. Default__SA2Pawn export 4716 gives 0.8 seconds. The HUD starts its timer when a teammate radio message arrives. Sprite 106 mirrors sprite 97 at offsets (7, −6) and (−6, −6) and replaces RGB with (128, 223, 224). The 13-frame loop runs at 30 Hz. Subimages 88, 91 and 94 retain their original alpha and start two frames apart.

In `SA2HUD.upk`, export 22 is `newMinimapProperty.warehouse`. The game selects that record and seeks to the frame named `warehouse` in `SA2HUD_Radar` (export 70). Sprite 39 uses shape 12 and subimage 11. Its 532×282 crop lies at (0,716) on `SA2HUD_Radar_IB` (export 232). Sprite 133 uses the smaller spectator view from subimage 111 on `SA2HUD_Radar_ID` (export 233).

For Warehouse, center the player at the following pixel in `minimap.rgba` and rotate the image about that position. Unreal yaw uses 65,536 units per turn, with positive screen Y downward.

```text
mapPixel = 0.13 * (worldXY + (1612, 1205))
degrees = -360 * ((yaw + 16634) & 65535) / 65536
```

Sprite 110 places the map at (115,113), the view cone at (116,115) and time text at (7,237). Its root Y scale is 0.9971. Scale each teammate's world displacement by 0.13, clamp the length to 100 pixels, then apply the same rotation and add (116,114). Those last two constants are `RadarRadius` and `RadarCenterForIcon` from `Default__SA2GFxHUD_Radar` in `SA2Game.u` (export 18312).

| File stem | Size | Subimage and placement |
| --- | --- | --- |
| `minimap` | 532×282 | 11, clipped to the radar circle |
| `radar` | 230×230 | 47, translucent overlay |
| `cone` | 161×124 | 55, local pivot (82,111) |
| `teammate` | 21×21 | 98, cyan ring |
| `timer` | 233×54 | 53, below the circle at (4,237) with centered 45 px Agency FB text |
| `overview` | 287×150 | 111, spectator map |

## Match display

| Output | Source and layout |
| --- | --- |
| `score` | `SA2HUD_TopScoreBar` export 80, sprite 37. Subimage 1 spans −261.5 to +261.5 at the top of the screen. The red and blue fields begin at (−159,−2) and (63,−3), using 55 px Agency FB in `#f48f8f` and `#8bf5ff`. The center field at (−45,2) shows the goal at 48 px. In clan games the script can substitute the round count. |
| `alive-red`, `alive-blue`, `dead` | Subimages 30, 27 and 24 from the same movie. Its player list begins at (−144,75). |
| `portrait-red`, `portrait-blue` | `SA2HUD_HPAndAmmo` export 59, sprite 37. Subimages 1 and 3 correspond to `SA2FamilyInfo_M_Red01` and `SA2FamilyInfo_M_Blue01`, the offline choices in `SA2TeamGame` lines 258–280. |
| `health-red`, `health-blue` | Sprite 56, normal frame at (0,881). The 296×199 composite includes the 70% portrait, subimages 38, 40 and 43 and the HP and AP labels. Center the two live values at local X 93 and 241, Y 132 at the top of their text fields. Both use 60 px Agency FB. |
| `ammo` | `SA2HUD_WeaponStat` export 91, sprite 16. Subimages 5 and 11 form a 372×181 panel with a slash at (251,98). The current and reserve values are right aligned near (248,89) and (361,112) in 84 px `#f4f4f4` and 59 px `#9dc1ce`. The weapon name uses 43 px text above them. |
| `m4a1-icon` | `SA2HUD_KillLog` export 64, frame 12 named `M4A1`, shape 107, subimage 106. |
| `crosshair` | `SA2HUD_Crosshair` export 50, subimage 17. The compact white reticle is a selected variant. The effective default is unknown. |
| `damage` | `SA2HUD_HitDirection` export 58, subimage 1, forward damage indicator. |
| `loading` | `MapLoading.upk` export 16 uses texture `WareHouse_I1` (export 46). The output takes the top 1920×1080 area of the 1920×1084 texture. |

## Scoreboard

`SA2HUD_Scoreboard` export 77 places sprite 146 at (436,268) on a 1920×1080 stage. Center `scoreboard.rgba` (1048×544) on screen. It combines the title and alternating team rows from texture exports 245 and 244 with header fills from shapes 28 and 36, dividers from subimage 110 and team kill boxes from subimage 106. The scaling grids on sprites 3 and 6 keep the borders at their original width. The composite leaves the text and clan-specific elements out.

Each team has eight rows at 45 px intervals. The first red row begins at (4,107) and the first blue row at (527,107). Relative to the row, the name, clan, kill and death fields are centered near X 180, 331, 440 and 491. The 517×44 `row-red` and `row-blue` highlights are subimages 45 and 113, placed two pixels below the row origin. `SA2GFxHUD_Scoreboard` lines 557–608 identify the highlighted player as the owner of the local player replication record.

## Font and provenance

`SA2Fonts.gfxfontlib` (export 3) maps `$AgencyFont` to Agency FB in `SymbolClass` tag 76. `tools/ui.py` reads its `DefineFont3` tag 75, decoding each printable ASCII glyph's straight and quadratic edges and original advance. The rasterizer samples at six times the target size and reduces the result to a 44 px em.

`agency.bin` contains 96 single-byte advances followed by a 1024×384 single-channel alpha atlas. Each glyph occupies a 64×64 cell in a 16-column grid, starting at ASCII 32. The final slot is blank. The baseline sits at Y 47 with a 3 px left inset. `agency.rgba` carries the same atlas as white pixels with alpha. The other fonts and non-ASCII glyphs remain in the supplied packages.

| Local source in `SA2Game/Content/SA-RE/UI` | SHA-256 |
| --- | --- |
| `MapLoading.upk` | `0fce1aa01fd0fd72e78a75de3dd92e8e2b536a30d43c9fb468124eb06e540495` |
| `SA2HUD.upk` | `d4f4e5f0c731fa0b08dafde1f09c8a54afbab34dea0fc1f15197b4d2e3d56fbe` |
| `SA2Fonts.upk` | `a55b556f22103d93f1513a51461feec939bb1de86d2a3ee46057d8aa85c4b322` |

I checked the round radar, top scores, bottom portraits and ammunition, and respawn progress against [a 2016 Warehouse recording](https://www.youtube.com/watch?v=opUf8ACVqbo&t=197s). Its 120-point match differs from the scripted 100-point test preset. The playback reference informs layout only. The art comes from the supplied build.

## Kill feed

The original `SA2HUD_KillLog` movie places five copies of sprite 162 in sprite 163 at 40-pixel intervals. Its AddKillLog method fills the first free row and rotates when full. SA2Game.u export 17968 sets the shared timeout to three seconds. SA2GFxHUD_KillLog lines 16–24 and 88 restart the clock after each rotation or new event. The client copies team and weapon data when the hit arrives so that changing weapons or leaving the match does not alter an existing row.

Sprite 152 supplies the following weapon frames. The extractor reads the original shape bounds for the packed sprites. Magnum uses a separate lossless texture. The headshot graphic comes from sprite 85, subimage 52.

| Weapon | Frame | Image |
| --- | --- | --- |
| G400 | 2 | 86 |
| USP45 | 3 | 88 |
| TRG21 | 5 | 92 |
| AK47 | 11 | 104 |
| M4A1 | 12 | 106 |
| M16 | 14 | 110 |
| Gurkha | 19 | 120 |
| Magnum | 54 | Magnum_nopack |

Team text uses the movie's orange and blue constants. The client fits long names to the available space. Name placement and text effects are approximate. Older data packs retain a weapon-name fallback.

Sprite 162 runs at 30 Hz. Its normal timeline occupies frames 1–14. The local killer or victim gets the focus timeline on frames 15–28. The client samples weapon opacity, scale, white flash, position and the black backing rectangle on those keys. Sprite 157 scales shape 155, a black rectangle with alpha 76/255. Rotation moves surviving rows to frame 13 or 27 so only the newest row animates. It approximates the movie's blur and text filters with the existing HUD shadow.

The movie checks for Wall Shot before Head Shot. A confirmed lethal hit through cover appends `Wall` to the server's K event, including for observers. The client draws sprite 85's frame 12 (subimage 82) for that event. Headshots still count for awards when the wall icon takes precedence.

## Bomb Mission clocks

The original SA2TeamBombGame stops the round countdown on planting. SA2GFxHUD_Radar_Time displays the stopped round clock at half brightness. The server still owns detonation and defusal. SA2GFxHUD_BombNotice supplies a separate countdown in hundredths, filling gaps between updates at 90% speed and retaining the final value for one second.

The importer reads 15 standalone textures from SA2HUD.upk export 41 and strips DXT padding using the external image bounds. The renderer centers the 800 by 1080 movie, uses the settled digit positions from sprite 32 frame 20, pulses the lamp over 30 frames and starts the site indicator on entry at frame 2 of sprite 39. The pulse curves approximate the 32 fps timeline. The initial blur and full Scaleform playback remain unimplemented. The supplied scripts refer to a configurable red clock threshold but no corresponding game configuration was found.
