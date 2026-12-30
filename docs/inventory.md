# Lobby toolbar and inventory

The inventory is the `SA2_Storage` movie in `SA2Item.upk` export 2. Its controls, card artwork, thumbnail library and selected-item details are separate objects. The lobby keeps its own toolbar over the active scene.

## Build

Run with a [local game directory](archives.md) available. The first tool supplies shared [menu artwork](menu.md) and full-size portraits. The second reads the original item, character, weapon and lobby packages and writes 62 [RGBA images](ui.md) under `build/assets/inventory`.

```sh
python3 tools/menu.py
python3 tools/inventory.py
python3 tools/scripts.py --class SA2GFxLobby_Storage --lines 60:75
python3 tools/scripts.py --class SA2GFxLobby_Storage --lines 279:326
python3 tools/scripts.py --class SA2GFxLobby_OriginalLobby --lines 588:650
```

Both tools support `--content` for the source Content directory and `--output` for the destination. Python and Pillow suffice for the static image extraction. Runtime text, selection, preview pawn animation and service-backed inventory changes remain separate.

## Toolbar

`SA2LobbyCBT` export 8 is `SA2_OriginalLobby`. Its MainToolBar instance is sprite 376 at (423,−1). The 1920×102 `toolbar`, `toolbar-storage` and `toolbar-shop` layers each start at (0,0). They include the central artwork in normal, inventory-selected and shop-selected states respectively. The supplied movie animates the battle icons and highlight. The exports use static representative frames. Draw translated text separately.

| Button | Left X | Label center X | Artwork |
| --- | ---: | ---: | --- |
| Shop | 604 | 657 | Basket |
| Inventory | 711 | 764 | Tools |
| Clan battle | 814.5 | 905 | Dog tags |
| Normal battle | 959.5 | 1016 | Crossed rifles |
| Clan | 1102 | 1154 | Shield |
| Record | 1207 | 1260 | Slate |

The four smaller labels use 15 px bold at about Y 6. The central battle labels use 17 px. The movie uses `#828c92` for ordinary navigation, `#c8cfd1` for the battle titles and `#dbb42a` for selected labels. Auxiliary controls are separate. Training, TV and ranking have authored left positions 497, 1315.5 and 1477. The exporter provides `icon-ranking` and the regular `icon-clan`. Other standalone icons are in the shared menu output.

Sprite 215 places MainMenu at (1715,0). Method 507, `OptionalMenu.OnChangedTopScene`, sets Exit visible only in OriginalLobby. In that scene it assigns local X 130 to Options and 70 to Credits. Other scenes move those to 185 and 130. The authored Exit control has local X 178. Method 525 tests replay availability for TV. Method 526 selects either clan creation or the clan control according to membership.

## Storage positioning

All coordinates below use a 1920×1080 stage. Sprite 708 has an authored origin of (557,97). The storage constructor, ActionScript method 464, requests right alignment with an offset of −158 for 16:9 and 16:10, zero for 4:3. The reference footage near 0:19 gives an effective origin of approximately **(375,97)** at 1920×1080. That position aligns the first tab near X 826 and the first card near X 836. The following positions use this calibration. They are estimates of the final scene position with exact relative offsets from the movie. The full original layout manager was not executed.

| Element | Position | Notes |
| --- | --- | --- |
| `panel` | (806,141) | 927×925 backing with the secondary tab strip |
| Main tabs | X 826, 1031, 1235, 1439 at Y 104 | Weapons, Characters, Items, Storage. `tab-first`, `tab-first-on`, `tab`, `tab-on`, `tab-hover` are 202×58 |
| Filters | X 833 + 139 × index at Y 159 | `filter-on` and `filter-line`, with the line at Y 203 |
| First result | (832,208) | Scroll region origin, three columns with 290 px pitch and 163 px rows |
| Scrollbar | (1699,217) | Vertical scroll control |
| Use or equip | (1384,706) | `use` and `use-hover`, 165×64 |
| Delete | (1550,706) | `delete` and `delete-hover`, 165×64 |
| Selected character | (833,771) | `info` at 611×266 and `info-red` or `info-blue` at 611×35 |
| Detail tabs | (1447,771), (1580,771) | Stats and Description using `info-tab`, `info-tab-on`, `info-tab-hover` |
| Detail body | (1447,800) | `info-side`, 263×239 |

Main tabs use 17 px `#9f9e8d` text and 18 px `#e3b108` when selected. Filter labels use 17 px `#818b96` normally and 18 px `#d2a71d` when selected. The original category table in method 464 provides these filters.

| Category | Filters |
| --- | --- |
| Weapons | All, primary, secondary, melee, other, supply boxes |
| Characters | All, red, blue, supply boxes |
| Items | All, change and reset, other, supply boxes |
| Storage | All, cash items, gifts, rewards |

## Result cards

Method 872 configures the horizontal SearchResult list with 290×163 cells and zero margin or gaps. Sprite 183 places each character or weapon child at local (4,9). The card origin is therefore X 836 + 290 × column and Y 217 + 163 × row. Rows beyond the visible area are scrolled. There is no character-specific fixed item order in this layout.

* Sprites 130 and 139 place the 288×164 blue and red card textures at (−4,−4). Use the `menu/card-*` textures and their hover and selected states. Weapon sprite 162 uses `inventory/weapon` or `inventory/weapon-hover` at the same offset.
* Use `portrait-<family>` at (0,2). These are the smaller, separately authored portraits from sprite 44 of `SA2ChaImgKit`. The exporter centers the 187 px portrait area in a 280×153 field, then applies the character frame offsets. This centering is a reconstruction. Full-size portraits in `menu/character-<family>` come from sprite 25. Female 07 uses the female 01 images.
* Names start at (7,7) in 17 px bold, `#7a99ae` for blue or `#a8a3a3` for red. Sprite 118 places the 36×36 `equipped` check at (183,120) and its gold status label at (222,128). The original `equipped-glow` animates over the border. Method 376 reads `bActivated` for this marker. Highlighting a card and equipping it are distinct states.
* The detail pane's graphic field starts at (971,763) with 0.9 scale. Its frame and team header begin at (833,771). The original movie has a video placeholder. The extraction supplies its static backing. The right side contains Stats and Description. Methods 498, 511 and 528 handle double-clicks, the Use button and the resulting item request. `SA2GFxLobby_Storage` lines 60–75 pass equipment requests to the server.

## Slot panel and weapons

The closed control `slots-open` sits at (794,200) and has a `slots-open-hover` variant. Sprite 675 reaches its open state at frame 7. Draw `slots` at (389,199). The two columns begin at X 412 and 617. Rows begin at Y 200 with 117 px spacing. The first column has slots 0–4 and the second has slots 5–9. Each `slot` texture starts at local (1,1), the number at (5,5), the name at (23,3) and the image at (8,22). Other supplied states are `slot-empty`, `slot-hover`, `slot-on` and `slots-close`.

`SA2GFxLobby_Storage` lines 302–322 look for stock or preset images for requests no larger than 256×128. The six exported images are exact stock textures from `SA2WeaponImages.upk`. Their assignments to the active loadout are visual matches. The package gives numeric names. A populated item table confirming those six item IDs was not recovered.

| Asset | Texture | Export |
| --- | --- | ---: |
| `weapon-m16` | WeaponImage_1 | 561 |
| `weapon-trg21` | WeaponImage_5 | 596 |
| `weapon-ak47` | WeaponImage_2 | 584 |
| `weapon-m4a1` | WeaponImage_3 | 593 |
| `weapon-usp45` | WeaponImage_12 | 573 |
| `weapon-gurkha` | WeaponImage_24 | 587 |

In-match weapon replacement uses a separate ten-row text list. Its prompts, key handling and timing are covered in [match menu details](menu-details.md).

The additional pistol thumbnails use WeaponImage_11 (Desert Eagle), WeaponImage_25 (Anaconda) and WeaponImage_28 (B93R). These assignments are visual matches.
