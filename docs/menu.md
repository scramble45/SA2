# Original lobby artwork and map radar

With a [local game directory](archives.md) available, run these from the repository root with Python 3 and Pillow.

```sh
python3 tools/menu.py
python3 tools/radar.py
python3 tools/scripts.py --class SA2GFxLobby_OriginalLobby --lines 588:650
python3 tools/scripts.py --class SA2GFxLobby_Storage --lines 60:75
python3 tools/scripts.py --class SA2GFxHUD_Radar_Minimap --lines 27:76
```

Both extractors read the supplied UE3 packages. Each supports `--content` for the original `SA2Game/Content` directory and `--output` for the destination. The [HUD image format](ui.md) uses two little-endian 32-bit dimensions followed by straight-alpha RGBA8 pixels, top row first. Menu textures include lossless BGRA data and DXT-compressed texture atlases. Scaleform tag 1009 can include an export name before the filename.

## Menu artwork

`tools/menu.py` writes to `build/assets/menu`. The following positions are relative to the original 1920×1080 stage, with Y increasing downward. The tool flattens selected normal frames and rounds fractional positions. It leaves text, input and scene transitions to the client. It neither executes ActionScript nor plays the embedded movies.

| File stem | Source and placement |
| --- | --- |
| `splash` | `SA2Game/Splash/PC/Splash.bmp`, 1600×900. |
| `logo` | `MapLoading.First5Min_I2`, export 38. The 960×324 logo crop starts at (480,384). The extractor derives alpha from the brightest channel of the black-backed art. |
| `lobby`, `customize`, `earth` | `SA2LobbyCBT.SA2_OriginalLobby` export 8, sprite 450. The three backdrop frames point to subimages 444, 446, 448. All are 1920×1080. `vignette` uses sprite 443's scaling grid. |
| `toolbar`, `tab-*`, `icon-*` | In the same movie, the toolbar begins at (423,−1). Training, shop, storage, clan battle, normal battle, clan, record, TV and ranking begin at screen X 497, 604, 711, 814.5, 959.5, 1102, 1207, 1315.5 and 1477. Options and exit buttons start at X 1837 and 1893. |
| `play`, `play-over` | Gold 312×100 buttons from `SA2LobbyCBT` exports 94 and 93. `SA2Shared` supplies the smaller 208×56 OK and cancel controls. |
| `options` | `SA2OptionCBT.SA2_Options` sprite 81. The 722×691 panel starts at (599,196). Tabs begin at (626,259) with 35 px spacing. Content starts at (758,260). Reset, OK and cancel start at X 627, 997 and 1150, Y 806. OK and cancel are scaled to 143×56. |
| `room-list` | `SA2LobbyCBT.SA2_RoomList` sprites 233 and 229, 1266×720 table at approximately (341,277). |
| `room` | `SA2Room.SA2Room` export 1, sprite 470 at (889,83). The 952×974 frame includes the team headers, eight row backgrounds on each side and the option panel. Place the map banner at local (31,82), the headers at (31,359) and (478,359), player rows at Y 410 with 55 px spacing and the action button at (653,860). |

`map-<key>` images are 614×346 previews. `banner-<key>` images are 682×269 room banners. Keys use the lowercase part between `Final_` and `_P`. The source is `SA2Assets.SA2_Map_Kit`, with IDs listed in `tools/menu.py`. Wave Defence uses the smaller Central Station card enlarged from 313×177. Lobby and First Five Minutes use crops of their backdrop and loading image. The Provence art exists in the package despite the absence of a corresponding persistent map in this archive.

## Character selection

`SA2GFxLobby_OriginalLobby` lines 588–650 use a preview pawn, select the current team and update the character from an item definition. The original `Character.chooseTeam` control starts at (1126,295), with two buttons 32 px apart. `SA2GFxLobby_Storage` lines 60–75 send the selected item to the server for equipment changes. Extracting static art alone does not implement that service.

`SA2Item` exports 33–36 and 51 provide the 288×164 `card-red`, `card-blue`, hover states and gold `card-selected` border. `character-<family>` uses the large portrait from sprite 25 of `SA2ChaImgKit.sa2chaimgkit`. The table matches its frame labels to the team portraits in `SA2HUD_HPAndAmmo` sprite 37 by appearance. These are internal label spellings.

| Family pair | Red | Blue |
| --- | --- | --- |
| `m_red01`, `m_blue01` | EagleEye | Rock |
| `m_red02`, `m_blue02` | Rider | Flash |
| `m_red03`, `m_blue03` | Pierson | Stingray |
| `f_red01`, `f_blue01` | Leona | Geni |
| `f_red02`, `f_blue02` | Viper | Scarlet |
| `f_red03`, `f_blue03` | Miya | Miya |
| `f_red04`, `f_blue04` | Niki | Niki |
| `f_red05`, `f_blue05` | Yasmin | Yasmin |
| `f_red06`, `f_blue06` | Kimjiyoon | Kimjiyoon |
| `f_red07`, `f_blue07` | Leona | Geni |

The original family packages for female 07 reference female 01 meshes, and the HUD reuses female 01 artwork. Female 04 and 05 have portraits, but lack matching family packages in the supplied original archetype directory. A portrait alone does not establish gameplay model availability.

## Radar calibration

`tools/radar.py` writes `minimap.rgba`, `loading.rgba` and `radar.txt` to `build/assets/maps/<Umap directory>` for the twelve additional PvP maps. Warehouse remains covered by `tools/ui.py`. The movie's normal radar sprite 39 supplies each map frame. The loading artwork is cropped to 1920×1080.

The calibration line stores `zeroX zeroY scale yawOffset`. The first three values come from `SA2HUD.newMinimapProperty`. The signed fourth value accounts for the map's base angle in degrees. With yaw in radians and a standard 2D rotation matrix, use the following formulas.

```text
yawOffset = round(16634 - MinimapAngle * 65536 / 360)
unit = 2 * pi / 65536
mapPixel = scale * (zero + rotate(worldXY, (yawOffset - 16634) * unit))
mapRotation = -yaw - yawOffset * unit
teammateRotation = -yaw - 16634 * unit
```

Projection checks covered all 186 non-clan `SA2TeamPlayerStart` exports across those twelve maps. Every spawn landed inside the respective minimap. The yaw bias rounds to one Unreal angle unit, including the −0.005° Monkey Garden adjustment.

### Returning from an idle battle

The original SA2PlayerInput resets NoInputTime on aim input or pressed keys. SA2PlayerController.PlayerWalking preserves the counter while out of that state and checks it once per second. CheckNoInputTime plays the character's Stay cue after seven seconds, warns after 50 and calls ExitRoom after 60. The client includes the eight-second boundary so a timer that starts in phase with the first input check still plays the prompt. Server snapshots and automatic weapon selection do not count as activity.

The replacement client uses English warning text and the existing room setup screen, keeping the room name and map for rejoining. It releases the match slot through CQ_LeaveRoom. Other players keep playing and the next human inherits captain if needed. This is a client behavior, not a server-enforced timeout. The original room membership after GetOutWhilePlaying and exact Scaleform warning placement remain unverified.
