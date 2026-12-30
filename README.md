# SA2 server

An independently developed, community-driven reimplementation of the Sudden Attack 2 client and multiplayer server for game preservation and interoperability. Original game assets are required and are not distributed through this repository.

*Sudden Attack 2* launched in South Korea on July 6, 2016. The [shutdown announcement](https://www.mk.co.kr/news/entertain/7446794) came just **23 days later**, on July 29. The [servers went offline](https://www.topstarnews.net/news/articleView.html?idxno=490097) on September 29, less than three months after launch.

Because the game was online-only, even a complete copy of the client could no longer start a match. Without access to the original game’s source code, we built **[Aftershock Engine](docs/ue3-parity.md)** and a replacement server around the surviving files so players can host matches and play together again.

Play on **13 maps** with **18 characters** and up to **16 players per room**. The server balances teams and can fill open slots with bots. Choose from 17 primaries, five sidearms, four melee weapons and the G400 grenade.

You need the replacement client and game data converted from build 00052. Only the [SA2R4 protocol](docs/protocol.md) is supported. Team Deathmatch supports all 13 maps. Bomb Mission is available on seven maps when the server has bomb sites enabled. Accounts, progression and purchases are unavailable.

## Join a match

1. Download the [Windows ZIP](https://github.com/scramble45/SA2/releases/latest/download/SA2-Windows-x86_64.zip) or [Linux tarball](https://github.com/scramble45/SA2/releases/latest/download/SA2-Linux-x86_64.tar.gz) from [Releases](https://github.com/scramble45/SA2/releases). GitHub’s “Source code” archives contain the repository. Neither client needs Python. Linux requires SDL2, OpenGL, libcurl and system CA certificates.
2. Extract the separately supplied `SA_Gamefiles.7z`, then extract the client into the same folder. The executable belongs in `build/` beside `assets/`. See the [install guide](docs/client-install.md) for updates.
3. Copy [master.example.cfg](master.example.cfg) to **`build/master.cfg`**. Replace the sample address, TLS hostname and player name below with your own.

```ini
ip=137.xxx.xxx.xxx
port=7443
tls_name=YOUR_APP.fly.dev
name=Alex
```

For Fly, you can use the server hostname in both `ip` and `tls_name`. For a trusted LAN, use the host's IPv4 address, port `7450` and an empty `tls_name=`. Keep your personal configuration out of Git.

Double-click **`build/sa2-client.exe`** or **`play.cmd`** on Windows, or run **`./play.sh`** on Linux. Open **Normal Battle** and click a room to join. To start one, choose **Create Room**, pick a map, name the room and press **Start**.

## Controls

| Where | Default controls |
| --- | --- |
| Lobby | Press Enter for lobby chat or B for Normal Battle. C opens characters, I opens weapons, M opens maps and O opens options. |
| Movement | WASD to move, Space to jump, Ctrl to crouch and Shift to walk. |
| Weapons | Press 1–3 to select a weapon, 4 for the G400, Q to switch back and R to reload. Left-click to attack. Right-click to use a sniper scope, aim the CM901 or an equipped M4A1 red dot, or use a melee weapon’s alternate attack. |
| Match | Enter opens chat, Tab shows scores and Esc opens the match menu. E requests quick respawn and N opens weapon replacement when available. |
| Display | F11 toggles windowed and borderless. The first launch defaults to 1280×720, Medium and 62 FPS. |

## Launcher flags

For example, `./play.sh --name Alex --max-graphics` uses the configured server.

| Flags | Effect |
| --- | --- |
| `--name Alex`, `--room Friday` | Set a player name and prefill a room. Use letters, digits, underscores or hyphens. |
| `--fly YOUR_APP`, `--connect 192.168.1.20` | Choose a Fly app over TLS or a trusted LAN server over plain TCP. Use `--port` to override the port. |
| `--map warehouse`, `--character f_red01`, `--quick` | Choose a [map and character](server/catalog.hpp) or skip the lobby to start playing. |
| `--max-graphics` | Use the highest detail, native resolution, 4× supersampling and uncapped FPS for this launch. |
| `--width`, `--height`, `--sensitivity` | Set window dimensions or mouse sensitivity. |
| `--proton` | Run the Windows ZIP on Linux with `./play.sh --proton`. Set `PROTON_DIR` to choose a Proton installation. |
| `--check-server` | Check the configured room directory and write the result to `build/sa2-client.log`. |
| `--local`, `--lan` | Use the optional development launcher `python3 play.py` and the separate server executable to start a private match or host on the LAN. |
| `--fill 2`, `--goal 100` | With the development launcher, set the local server's minimum player count including bots and the kills needed to win. Use `--fill 0` to disable bots. |
| `--demo`, `--seconds 10`, `--capture frame.ppm` | Automate movement and firing, limit play time and save the last frame. Captures require a time limit. |

Choosing a destination with `--fly`, `--connect`, `--local` or `--lan` ignores `master.cfg` for that launch, including the saved name and room.

## Run a dedicated server

With the Linux server binary and game data installed, run this from the game folder.

```sh
./build/sa2-server --assets build/assets --bind 0.0.0.0 --port 7450 --fill 2 --goal 100
```

One server supports up to 16 rooms and 64 connections, including lobby lookups. Names are unauthenticated. Restarting clears rooms and scores. Set `SA2_ROOM` to restrict the server to one private room.

The [hosting guide](docs/hosting.md) covers Docker, Fly, GitHub Actions and live health checks. The [client workflow](.github/workflows/release-clients.yml) builds on client changes and publishes version tags after Linux and Proton rendering tests pass.

## Build from source

On Linux, install GCC, Make, SDL2, OpenGL and libcurl development libraries. Extract the game data into the repository or [prepare the original archives](docs/archives.md) and run `make data`. Use `make native` for Linux or `make windows` with a MinGW-w64 toolchain, SDL2, curl and unzip. The Windows build fetches checksum-verified libcurl and CA files. Run `make package-server` to build the server-only Fly bundle.

For implementation details, see [map conversion](docs/level.md), [character models](docs/models.md), [animation](docs/preview-poses.md), [sound](docs/audio.md) and [graphics settings](docs/settings-evidence.md).
