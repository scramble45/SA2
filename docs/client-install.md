# SA2 client

The Linux and Windows clients run on **Aftershock Engine**. The startup screen shows the engine name while the client loads the menu and sound files.

Both clients connect directly to your server without Python. Windows 11 x64 includes the system libraries needed by the Windows client. Keep the supplied SDL2.dll next to the EXE. Linux needs SDL2, OpenGL drivers, libcurl and system CA certificates.

If you received a private `SA2-Windows-Full.zip`, extract the whole folder once and start at step 3. Check the existing configuration before replacing anything. The standalone client downloads contain the executable and runtime files. Game data is supplied separately.

1. Extract the **entire** client ZIP or tarball into a game folder such as `C:\Games\SA2`. When upgrading, keep your existing assets, settings and `master.cfg`.
2. Extract **one** of the following data archives with its directory structure intact. Both contain the same game data.

   | Archive | Where to extract it |
   | --- | --- |
   | `SA_Gamefiles.7z` | The folder containing `play.cmd`, for example `C:\Games\SA2`. Merge the two `build` folders. |
   | `SA_Assets.7z` | The folder containing `sa2-client.exe`, for example `C:\Games\SA2\build`. This archive starts with `assets`. |

   In 7-Zip, use **Extract Here** in the chosen folder. Check that `assets\menu\lobby.rgba` exists relative to the executable. If extraction created another folder named after the archive, move the entire `assets` folder beside the executable. Older installs missing only `soldier-materials.bin` can use `SA_CharacterMaterials.7z` in the folder containing `play.cmd`.

3. Copy `master.example.cfg` to `build/master.cfg` if you don't already have one. On Windows, enable file name extensions in Explorer to check for an extra `.txt` suffix.
4. Enter the server address and choose a player name with up to 16 letters, digits, underscores or hyphens. For Fly, use the same hostname in both fields or replace only `ip` with the dedicated IPv4 address.

```ini
ip=YOUR_APP.fly.dev
port=7443
tls_name=YOUR_APP.fly.dev
name=Alex
```

On Windows, check for these files after extraction.

```text
SA2/
  play.cmd
  master.example.cfg
  build/
    sa2-client.exe
    SDL2.dll
    master.cfg
    assets/
      menu/lobby.rgba
      CM901/weapon.bin
      CM901/sight.bin
      hair/
      water.bin
      preview/ak47.bin
      movement/soldier.pose
      movement/soldier.motion
      movement/soldier.actions
      light-volume.bin
      particles.txt
      particles/
      weapon-fx/bursts.txt
      soldier-materials.bin
      ...
```

Double-click **build/sa2-client.exe** or **play.cmd** on Windows. Run **./play.sh** on Linux. Choose **Normal Battle** to see matches. Click a room to join, or choose **Create Room**, select a map, enter a room name and click **Start**. Press Esc for match options or to leave.

If the client fails to start, check `build/sa2-client.log`. To test the configured server without loading a map, run `play.cmd --check-server` on Windows or `./play.sh --check-server` on Linux. A successful check writes `SA2R4 directory OK` to the log. For a trusted LAN, set `ip` to the server address, use port 7450 and leave `tls_name=` empty. Hosting requires a separate server executable.

## Lobby and chat

The home screen shows the roster of your configured room. Press **B** to browse other matches. Press **Enter** on Home or click the chat input in the lower left to write a public lobby message. Press **Enter** to send or **Esc** to cancel. Click **All**, **Lobby** or **System** to filter, use the wheel to scroll, or click **−** to collapse the panel. The count shows people connected to lobby chat. In a match, Enter opens that match’s separate chat.

Only public servers with LC1 support offer lobby chat. Anyone in the lobby can read your messages, so keep room codes and personal details private. Names are chosen by players. The client accepts up to 96 printable ASCII characters.

## Map rotation

In **Create Room**, select a starting map and turn **Map Rotation** on. Leave it off to repeat the selected map. With a full install the room cycles through 13 Team Deathmatch maps or seven Bomb Mission maps in catalog order, starting on the selected map. Bomb Mission changes maps after the series ends. Individual rounds stay on the same map.

For a custom order, add a comma-separated list to the launch command.

```sh
./sa2-client --quick --room Friday --rotation WareHouse,Duo,Salvatore
./sa2-client --quick --room FridayBomb --bomb --rotation 3Supply,Mansion,Waterfall
```

Windows accepts the same flags after `sa2-client.exe`. Use `--rotation all` for the full set. A custom list needs at least two different maps. The first map starts the playlist unless you select another entry with `--map`. The list wraps after the last map.

Everyone joining a rotating room needs v0.1.71 or later and the maps in the playlist. Friends can join from **Room List** without setting any flags. The room creator sets the order. Joining an existing room keeps that room's settings. Older clients can still play in fixed-map rooms.

## Primary weapon

Open **Inventory → Weapons**, filter by slot, select an item and click **Equip** before joining. Scroll over the cards to see additional weapons. Each selection lasts for the current session. The defaults are M4A1, USP45 and Gurkha.

With v0.1.74 data on a WX1 server you can select the following weapons by name. For example, launch with `--primary KSG12 --secondary B93R --melee TigerStripe`.

| Flag | Choices |
| --- | --- |
| `--primary` | M4A1, AK47, M16, CM901, MP5, TRG21, AK103, Dragunov, Famas, KSG12, M249, M870, P90, PSG1, SSG69, WinchesterM73, RPG7 |
| `--secondary` | USP45, Magnum, DesertEagle, Anaconda, B93R |
| `--melee` | Gurkha, CombatKnife, TigerStripe, Axe |

Right-click to cycle sniper magnification. PSG1 has a single zoom level. The M870 and KSG12 load individual shells. Fire interrupts the reload once a shell is available. Press **3** to draw your melee weapon and use either mouse button to attack. Press **4** for a G400. The temporary strip below the crosshair shows your equipment. Confirmed damage appears above the strip. The injury diagram on the left shows where you hit an opponent.

To use the **CM901**, equip it in Inventory or launch with `--primary CM901`. Its open reflex sight is already attached. Use the right mouse button to aim. The M4A1 sight option is separate. The CM901 needs a server advertising CM1 and matching game data.

With the updated game data, choose **Secondary** and equip **USP45**, **Magnum**, **DesertEagle**, **Anaconda** or **B93R** independently of the primary. Press **2** in a match to draw it. You can also launch with `--primary TRG21 --secondary Magnum`. The default sidearm is USP45. Magnum requires a server that advertises MG1. The other three additions require PT1 and the v0.1.67 pistol data or newer. The cumulative v0.1.69 pistol update adds third-person recoil tracks for all 18 characters. Extract the pistol update alongside your existing `build` folder. Launch with `--secondary DesertEagle`, `--secondary Anaconda` or `--secondary B93R`. Hold fire for the automatic B93R. The other pistols fire once per press.

In v0.1.53, `weaponBob=0` in `build/sa2-settings.ini` gives reduced camera motion by default. Set `weaponBob=1` for full camera motion. Both retain weapon sway.

For v0.1.52, copy `movement/contacts.txt` from the latest game data into `build/assets/movement/` for synchronized third-person footsteps.

For ladder sounds in v0.1.51, update `build/assets/audio/surfaces.txt` and all 28 `ladder*.wav` files together. Older banks still work without the new sounds.

With v0.1.46, copy `teammate-up.rgba`, `teammate-down.rgba` and `teammate-dead.rgba` into `build/assets` from the updated game data. Older packs still show living teammates as dots.

With v0.1.45 and updated game data, you see your first-person hand signals and radio waves on the minimap for teammates. Keep the `signals` folder and `radio-0.rgba` through `radio-2.rgba` inside `build/assets`. With v0.1.44 and updated movement files, other players can see your hand signals when you use Z, X or C followed by a number from 1 to 6. Radio voice and text remain team-only.

For AK47 and Magnum third-person reloads as well as MP5 and TRG21 movement and aiming, use client v0.1.43 or later and update the entire `build/assets/movement` directory together. Older clients cannot read the expanded animation files.

With v0.1.40 game data and a server advertising MP5, choose **MP5** under **Primary** or launch with `--primary MP5`. Hold fire for automatic bursts.

For the TRG21, use v0.1.27 game data and a server advertising SR1. Merge the updated `build/assets` folder, keeping your settings and server configuration. Right-click cycles between 20° zoom, 7° zoom and the normal view. Stop moving for a steady scoped shot. Left-click once per shot. The bolt cycles automatically and returns you to the selected zoom.

## Graphics and upgrades

Use **Options → Handling → Field of View** for a 70–120 degree slider or the 85, 90, 100, 110 and 120 shortcuts. Press **Apply** to save. The default stays at 90. The slider sets horizontal FOV at 16:9. Ultrawide shows extra scenery at the sides. Scope and sight magnification remain fixed.

The inventory saves your character for each team, last team, primary, sidearm and melee weapon in `build/sa2-loadout.ini`. Keep that file and `build/sa2-settings.ini` when upgrading. Launch flags override the corresponding slots for that session.

For v0.1.75, keep the v0.1.74 game files and merge the private `SA2-Update-v0.1.75.zip` into the installation root on Linux or Windows. Install the new client separately. The update adds local lighting for characters and weapons, scope glass and the original environment captures. The client falls back to simpler lighting and lens shading without these optional files. A full v0.1.75 installation already includes them.

For v0.1.74, install the updated client and matching private game files on each machine. If you already have the full v0.1.73 data, extract `SA2-Update-v0.1.74.zip` alongside the existing `build` folder, merging folders and replacing changed files. This data update includes the weapons, CM901 attachment materials, combat HUD, and corrected ramp, wall and floor collision. It leaves the executable, configuration and settings alone. Without matching collision files, your client can disagree with the server about where you can walk.

In **Options → Graphics → Max FPS**, choose **Uncapped** and press **Apply** to remove the client frame limit. New installs use 62 FPS. **High** and **Medium** lighting keep more detail on bright surfaces when the graphics driver supports floating-point rendering. The v0.1.6 lighting changes work with the v0.1.5 data files.

### Updating from v0.1.4

The previous game data still loads. To see the new player animations, light samples, fire, smoke and weapon effects, merge the updated `build/assets` folder into your installation on either platform. The new files also include a lighting volume and particle table in each `maps/<level>/` folder. Replace the executable at the same time. Keep your own `build/master.cfg` and `build/sa2-settings.ini`.

Choose **Options → Graphics → Quality → Max Graphics** and apply to enable the highest detail, shadows, ambient occlusion, 4× supersampling and uncapped FPS. This keeps your resolution, screen mode and brightness. Choosing a lower quality disables supersampling and leaves the FPS setting independent.

Under **Options → Graphics → Max FPS**, select **Uncapped** to remove the game's frame limit. A new profile starts at 62 FPS. The 84 and 120 FPS choices are still available. Use `--uncapped` for a single launch or `--max-graphics` for the highest preset with no cap. The maximum flag also enables **Graphics → Supersampling → 4X**. This renders twice the width and height for smoother edges. Leave it off for higher frame rates or lower GPU memory use. It defaults to off and skips doubling above a 4K pixel budget or the hardware size limit. Graphics drivers and desktop compositors can still limit the display rate.

### Bomb Mission preview (v0.1.61)

Choose **Bomb Mission** in the room list or Create Room and select a map. The default is 3rd Supply Base. Have a friend join the waiting room in the same mode. Play starts automatically with both teams present. The first team to five rounds wins. To join by name, use `./play.sh --quick --bomb --room Supply` or `play.cmd --quick --bomb --room Supply` on a B1 server.

On a B2 server, use the same map on both clients, for example `./play.sh --quick --bomb --map Waterfall --room Falls` or `play.cmd --quick --bomb --map Waterfall --room Falls`.

| Sites | Map codes for `--map` |
| --- | --- |
| A | ASupply, Duo, Salvatore, Waterfall |
| A and B | 3Supply, Mansion, RadarSite |

Red can plant at a marked site. Crouch, stop moving, aim at the floor and hold **Use** (default **E**) for seven seconds. Blue can aim at the planted C4 and hold **Use** to defuse. Stay close and keep the device in sight. The fuse lasts 40 seconds. After dying, wait four seconds or press primary fire to watch a living teammate in first person. Use primary and alternate fire to cycle forward and backward. When the watched player dies, either fire button skips their death camera. If no teammate survives, the camera remains at the last death scene until the round ends.

With v0.1.72 the radar clock stops when C4 is planted. A separate fuse countdown appears below the score. Extract the private Bomb HUD update beside your existing `build` folder to install the 15 images under `build/assets/bomb-notice`. Older data uses text for the countdown. The full Windows archive includes the images.

The preview retains text instructions and site markers. First-person C4 handling, objective animations, halftime switching and additional camera modes are still missing. Rooms start without bots and close to new players once play begins. For now both teams use standard kits.

With v0.1.57, merge the Bomb Audio update into the game folder containing `build` on either platform. Check for `build/assets/audio/bomb.txt` and 39 `call-Bomb-*.wav` files. The updated full Windows archive already contains these. Older game data still loads with the new objective sounds disabled.

For the planted C4 on all maps, include `build/assets/C4/planted.bin` and `build/assets/C4/digits.rgb`. Run `python3 tools/planted_model.py` from the project root with the original packages available to regenerate them. The display uses the original background and digits with reconstructed layout and lighting.

### M4A1 red dot (v0.1.62)

Extract the Precision update beside the existing `build` directory, or use the updated full Windows archive. In **Options → Control**, set **M4A1 Sight** to **Red Dot**, choose **Click** or **Hold** under **Precision Aim**, and apply the changes. Equip the M4A1 and use Special Function 1 (right mouse by default). Stock remains the default. If the option is missing, check for `build/assets/rifles/M4A1/sight.bin` and `sight.txt`. The two original zoom sounds use `build/assets/audio/precision.txt`, `ads-in.wav` and `ads-out.wav`.

The v0.1.63 Precision update adds `build/assets/rifles/M4A1/metal.bin` for the rail and optic surface detail. Older sight packs still work with simpler shading.
