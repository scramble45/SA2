# SA2 server

The dedicated server lists open matches and runs team deathmatch for up to 16 players per room. One process hosts up to 16 rooms with a total of 64 concurrent connections including lobby lookups. The native Linux build and Windows x64 build under Proton can share a match. The new programs use the [SA2R4 protocol](docs/protocol.md), with game data converted locally from build 00052 / revision 100701.

## Play

With the programs and assets installed, run one command from the project folder. The launcher requires Python 3.11 or newer. Use `play.cmd` in place of `./play.sh` on Windows.

```sh
./play.sh --name Alex
./play.sh --proton --name Alex
./play.sh --max-graphics --name Alex
```

Each command starts a private local server and shuts it down when the client exits. The default fills the room to two total players with a bot. Set `--fill 0` to play without bots or `--fill 6` to fill to six. To select a specific Proton installation, set `PROTON_DIR` to the directory containing its `proton` executable. A separate prefix is created under `work/proton-client`.

The normal first launch uses 1280×720 windowed, Medium quality and a 62 FPS cap. `--max-graphics` selects High, 120 FPS and the desktop resolution for that launch. Options are saved on Apply. Display changes have a 15-second confirmation timer. See [graphics, audio and controls](docs/settings-evidence.md) for the exact choices and remaining differences.

| Screen | Controls |
| --- | --- |
| Lobby | C selects a character, M opens maps, O opens Options, and Enter starts. Click a name or room to edit it. |
| Match | WASD moves, Space jumps, Ctrl crouches, Shift walks and the mouse aims. Left click fires. Right click stabs with the Gurkha. The stock M4A1 and USP45 have no zoom. |
| Weapons | 1 selects M4A1, 2 selects USP45, 3 selects Gurkha, Q switches to the previous weapon and R reloads. |
| Multiplayer | Enter opens or sends chat, Tab shows scores. Esc opens the match menu. Enter opens the leave prompt and Enter confirms it. E requests quick respawn when available. N opens eligible weapon slots. |
| Display | F11 toggles borderless and windowed. Bindings can be edited in Options. |
| Preview scenes | WASD flies, Space and Ctrl change height, R resets the camera and Esc returns to the map list. |

## Game files

`SA_Gamefiles.7z` contains **only runtime data**. Extract it into an empty game directory. It creates `build/assets/` there. Keep the directory structure when adding the matching client release later. The launcher scripts belong in the game directory and the executable files go directly inside `build/`, beside `assets/`. The archive has no launcher, server or client executable, DLL, source, original account files, saved settings or test output. It cannot start a game on its own.

The current data build has 835 files totaling 13,066,076,825 bytes after extraction. It supplies 18 character families, the three playable weapons, original animations, reduced body rigs, map art, lighting, render settings, navigation, audio and UI data. Future features may need additional files.

| Availability | Original level directories represented |
| --- | --- |
| Team deathmatch | WareHouse, CrossCounter, Duo, 3Supply, ASupply, CastleTown, MGarden, Mansion, NigerDelta, RadarSite, Salvatore, StormVill, Waterfall |
| Free camera only | Lobby, First_5min, WaveDefence |

Those are all 16 persistent levels under `SA-RE/Umap` in the [supplied build](docs/archives.md). The 139 .umap files include many sublevels for art, sounds, lighting, logic and special modes. EnvyEntry and LobbyDedi are program levels without opposing team starts. The [Provence preview images](docs/menu.md) have no corresponding persistent level in these archives.

## Choose a master server

Edit `build/master.cfg` beside the client. The build creates a private copy of [master.example.cfg](master.example.cfg) once. Changes take effect on the next launch. Both clients and the launcher read it. Keep the file out of releases and Git. A room is optional. Public servers advertise matches by default. Use a separate optional `room=NAME` only to prefill a specific room.

```ini
ip=137.xxx.xxx.xxx
port=7443
tls_name=YOUR_APP.fly.dev
name=Alex
```

Both addresses are placeholders. Use the IP and TLS hostname provided by your host. To connect by name, use that hostname for both fields. Keep port 7443. Save, run `./play.sh` on Linux or `play.cmd` on Windows and choose **Normal Battle**. For a different Fly server, replace `ip` with its address and use its DNS name in `tls_name` for certificate verification. TLS uses the Python relay in `play.py`, including when the native executable opens a TLS config. Launch Proton through `./play.sh --proton`. For a trusted LAN, set `ip` to the host, `port=7450` and leave `tls_name=` blank. Blank IP starts a private server via the launcher or connects directly to loopback from a standalone client. A blank port uses the transport default.

Use `--local`, `--lan`, `--connect` or `--fly` to override the configured destination for one launch. Each also clears the private file's name and room for that launch. Otherwise explicit name, room and port flags override individual settings. The environment variable `SA2_ROOM` takes precedence over the file in the launcher.

## Play with friends

On a trusted LAN, one player hosts and the others join the host's local IPv4 address. Open Normal Battle to browse rooms or start a new one. Names accept up to 16 letters, digits, hyphens or underscores. Public room names accept up to 40 of those characters. The room list selects the active map when you join. The first human chooses the map. The server balances teams, replacing bots when people join.

```sh
./play.sh --lan --name Alex --room warehouse01
./play.sh --connect 192.168.1.20 --name Sam --room warehouse01
```

Substitute the host address in the second command. The LAN transport is plain TCP on port 7450. Use a trusted network. To run just the Linux server from the project root, use the following command.

```sh
./build/sa2-server --assets build/assets --bind 0.0.0.0 --port 7450 --fill 2 --goal 100
```

Without a bind argument the server listens on loopback. For a single private room, set the server's `SA2_ROOM` environment variable to a private code before starting it. Without that variable clients can make new rooms. Names are unauthenticated. Scores and rooms exist only in memory.

## Fly.io
For GitHub deployments, follow the [one-time setup](docs/hosting.md#deploy-from-github-actions). The [workflow](.github/workflows/deploy-fly.yml) deploys server and hosting changes pushed to `main` and supports manual runs. It checks the running image, Fly health and a live two-player match. The commands below are for deploying directly.

Extract `dist/SA2-server-fly.tar.gz` into its own directory. It contains the static Linux x86-64 server, Dockerfile, Fly configuration, Docker ignore rules and the collision and navigation tables for all 13 arenas. No game client or art package is required on the host.

The [hosting guide](docs/hosting.md) covers dedicated IPv4 allocation, shared IPv4, pricing and verification. The default keeps one machine running in the primary region. The template uses one machine so players in a room reach the same in-memory match. It terminates TLS at the Fly proxy on port 7443 and delivers TCP to port 7450. See [Fly services](https://fly.io/docs/networking/services/) and [Fly configuration](https://fly.io/docs/reference/configuration/). Deployment creates infrastructure in your Fly account and can incur charges. Choose a unique app name and run the deployment commands from the extracted directory after logging in.

```sh
fly apps create YOUR_APP
fly deploy -a YOUR_APP --ha=false
```

Then run the client from the game directory. The launcher verifies the server certificate for the app hostname and provides a temporary loopback relay to the game.

```sh
./play.sh --fly YOUR_APP --name Alex
```

The first deployment used Fly’s remote builder and a single Chicago machine. Run `python3 tests/live_master.py --hostname YOUR_APP.fly.dev` for a short live test of TLS, room discovery, joining, firing and cleanup. It briefly creates a public test room.

## Build and verify

Use a Linux x86-64 build environment with GCC, Make, SDL2 development files, compatibility OpenGL with GLSL and framebuffer support, Python 3.11+, NumPy, Pillow, FFmpeg and 7-Zip. Windows cross-compilation also needs x86_64-w64-mingw32 GCC, SDL2 and winpthreads. For the visual and network tests install Xvfb, xauth, xdotool, ImageMagick, OpenSSL and Proton.

If you have the data archive, extract it into the repository and skip the asset conversion steps. Otherwise place both [original archives](docs/archives.md) in the project root and run the first two commands. The model importer can read the nested asset ZIP directly from the outer ZIP. The converted files and original archives stay out of Git.

```sh
7z x -aos -owork SuddenAttack2.7z
make data
make -j5 all build/server-static
make package-server
```

Use `make native` for just the native binaries. Run `make gamefiles` to generate a new archive from the existing asset tree. It refuses to overwrite an existing archive. For a different destination use `python3 tools/gamefiles.py --output another.7z`.

```sh
make check
make check-render
bash tests/menu.sh
bash tests/render-maps.sh
bash tests/crossplay.sh
python3 tests/gamefiles.py
```

The full analysis tests require the original packages and conversion reports. To verify an extracted data-only release with the separately compiled binaries, set `SA2_TEST_DATA` to the absolute path of its `build` folder when running the menu or map tests.

## Compatibility limits

The original executables remain untouched. In the [stock startup tests](docs/startup.md) the original Win64 program stopped at CodeMon before connecting to the local server. The original lobby protocol, publisher services and UE3 networking remain unresolved. Windows binaries were tested under GE-Proton11-20. A native Windows session remains unverified.

The replacement uses the supplied [map placements](docs/level.md), [lighting](docs/lighting.md), [models](docs/models.md), [weapons](docs/sidearms.md) and [sound banks](docs/audio.md). Collision, rendering, [death physics](docs/ragdoll-rig.md), menus and gameplay rules are approximations. Original objective and story modes, the entire inventory, social services and several [settings](docs/controls-evidence.md) still need work. Playing a map here does not establish retail parity.
