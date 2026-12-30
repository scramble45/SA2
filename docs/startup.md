# Original client startup

The question is whether a lobby endpoint alone lets build 00052 start a match. This remains unverified.

* REA identified the launcher PE resources as `ev_c28712d8c3f373bb89b0689f3114550d3e929c6b1d42c2487e518d4e79e43921`. See [archive evidence](archives.md) for digests. The game PE resource reader rejected an incompletely file-backed resource range. The Hopper provider exited with code 72 on this host. No native decompilation result is claimed.
* Local UTF-16LE string inspection plus `objdump -d -M intel` shows the launcher referencing the command-line strings `-LobbyServerIP=`, `-LobbyServerPort=` and `-MessengerServerDomain=` at instructions 0x4081b5, 0x4081d4 and 0x4081f3. The script packages describe separate lobby, messenger and match flows. This does not establish the lobby wire format.
* In an isolated virtual desktop with only loopback, Proton 10.0-4b using WineD3D reached a CodeMon Error dialog displaying 0x70020000 on both builds. The Win64 test used Warehouse team play and Win32 used the F5min campaign. No successful lobby or gameplay was observed. GE-Proton11-20 also showed the CodeMon error with no arguments on Win64. The failure did not require a custom map argument. The test cannot distinguish a missing service from runtime incompatibility. Native Windows was not tested.
* The isolated GE launcher opened its own window. Running the 32-bit game under GE also logged Vulkan initialization failure in the virtual desktop. Neither run established gameplay. No CodeMon service or response is emulated. None of the original executables have been patched.

For repeatable tests on this Linux host, first extract the 7z as described in the archive notes. Use `tools/proton-check.sh launcher`, `tools/proton-check.sh win64` or `tools/proton-check.sh win32`. These commands require Bash, Bubblewrap with user namespaces, Xvfb, xauth, xwininfo, iproute2, ImageMagick and a working Proton distribution. Override `PROTON_DIR` for another installation. The probe makes a private copy of the binaries and Proton, mounts the original content read-only and keeps the prefix, screenshots and logs in the printed work directory. It ends after at most 15 two-second polls once Xvfb starts. No user credentials are needed. The stock Proton 10 Steam logging environment also produced a Steam initialization assertion in this setup, so GE is the default for the repeatable test.

The separate playable implementation uses local data from the supplied client. It defines a new protocol. Its results are not evidence of the original retail network service.

## REA executable follow-up for character and lobby work

REA's GNU objdump adapter read the actual client executables without running them. The section and symbol requests completed on both files.

| SA2.exe | Section headers | Symbol table |
| --- | --- | --- |
| Win64 | `ev_4a1e81ce2fb79e19e8a96fdb3264ce2e2010a7ec5cbfbf6b2b35abc9723447cf` | `ev_4d7e09a3165985b3fceb9df3f29c703d65d7a0bbf986cea55351477257639e8e` |
| Win32 | `ev_9e96905ff822ffcdcf7e569c75d728448c2ad32ed0abf7e2ab34ce5dfb72cb48` | `ev_93d446cd89921eabd9f5d7a54b066804e5ecd0227306c5dd04a62345d25891a3` |

The files are PE x86-64 and i386 respectively. Neither exposed COFF symbols. A separate local search with GNU strings, in single-byte and little-endian wide modes, returned no lines matching `SA2GFx|SA2Room|SA2Server|SA2Lobby|SA2FamilyInfo|InGameWare` case-insensitively. That leaves the native implementations unresolved. The supplied SA2Game.u exports and asset links give direct evidence of the red and blue default families, the Scaleform screen resources and the sound cue graph. Those resources remain the basis for the playable reconstruction.

## Stock client against the private lobby

With Warehouse simulation tables in `build/assets`, use the following commands from the repository root. The last two commands are independent tests. Each creates a fresh prefix, starts a loopback-only server and verifies that the packaged Windows replacement client can read the room directory. The control can take up to 90 seconds on first launch.

```sh
make build/server-static
bash tools/build_clients.sh
tools/proton-check.sh local-lobby
tools/proton-check.sh local-lobby32
```

The probe passes the launcher's lobby arguments to the original executable and counts additional TCP accepts on 127.0.0.1 port 7450 without recording payloads. Exit 3 means the control succeeded and no additional TCP connection arrived during the observation period. An accept alone would establish reachability only. The `result` file records the count and, if the game exited during observation, Proton's exit code.

| Build 00052 under GE-Proton11-20 with WineD3D | Windows directory control | Stock TCP connections | Dialog | Proton exit |
| --- | --- | ---: | --- | ---: |
| Win64 | Passed | 0 | CodeMon Error 0x70020000 | 5 |
| Win32 | Passed | 0 | CodeMon Error 0x70020000 | 1 |

These tests leave open whether the native argument parser used those settings or how startup behaves with native Windows or external services. The original files remain unchanged.

There is also a protocol gap. SA2Server #39428 declares separate lobby and messenger endpoints. RestoreLobbyServerConfig calls the native GetFirstLobbyServerIP and GetFirstLobbyServerPort functions. SA2RoomSystem.StartAsClient subsequently starts a separate game connection with map, mode, battle and room data. Our [SA2R4 server](protocol.md) expects a text greeting from the replacement client. The stock transport and handshake remain unverified.
