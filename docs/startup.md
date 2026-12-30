# Original client startup

In the isolated Proton tests below, build 00052 stopped at a CodeMon error before the local lobby accepted any connection. Native Windows behavior and retail protocol compatibility remain open questions.

* REA identified the launcher PE resources as `ev_c28712d8c3f373bb89b0689f3114550d3e929c6b1d42c2487e518d4e79e43921`. See [archive evidence](archives.md) for digests. The game PE resource reader rejected an incompletely file-backed resource range. The Hopper provider exited with code 72 on this host. Later Ghidra runs covered the [launcher](#launcher-and-game-failures) and [both game executables](#decompiling-the-two-game-executables).
* Local UTF-16LE string inspection plus `objdump -d -M intel` shows the launcher referencing the command-line strings `-LobbyServerIP=`, `-LobbyServerPort=` and `-MessengerServerDomain=` at instructions 0x4081b5, 0x4081d4 and 0x4081f3. The script packages describe separate lobby, messenger and match flows. This does not establish the lobby wire format.
* In an isolated virtual desktop with only loopback, Proton 10.0-4b using WineD3D reached a CodeMon Error dialog displaying 0x70020000 on both builds. The Win64 test used Warehouse team play and Win32 used the F5min campaign. No successful lobby or gameplay was observed. GE-Proton11-20 also showed the CodeMon error with no arguments on Win64. The failure did not require a custom map argument. The test cannot distinguish a missing service from runtime incompatibility. Native Windows was not tested.
* The isolated GE launcher opened its own window. Running the 32-bit game under GE also logged Vulkan initialization failure in the virtual desktop. Neither run established gameplay. No CodeMon service or response is emulated. None of the original executables have been patched.

For repeatable tests on this Linux host, first extract the 7z as described in the archive notes. Use `tools/proton-check.sh launcher`, `tools/proton-check.sh win64` or `tools/proton-check.sh win32`. These commands require Bash, Bubblewrap with user namespaces, Xvfb, xauth, xwininfo, iproute2, ImageMagick and a working Proton distribution. Override `PROTON_DIR` for another installation. The probe makes a private copy of the binaries and Proton, mounts the original content read-only and keeps the prefix, screenshots and logs in the printed work directory. It ends after at most 15 two-second polls once Xvfb starts. No user credentials are needed. The stock Proton 10 Steam logging environment also produced a Steam initialization assertion in this setup, so GE is the default for the repeatable test.

The separate playable implementation uses local data from the supplied client. It defines a new protocol. Its results are not evidence of the original retail network service.

## Bottles startup comparison

In an offline copy of the Bottles 67.13 Gaming configuration, running `Binaries/Win64/SA2.exe` directly used Windows 10, GE-Proton11-20, fsync and DXVK 2.7.1. The saved shortcut launched `SuddenAttack2.exe` with no arguments and stayed at the launcher's small dialog. Its esync setting fell back to the runner default.

The direct run showed the CodeMon Game Protection System splash, followed by error `0x70020000` for about five seconds. The console reported `0xc0000005` on exit. The original 1280×800 test desktop missed the 351×205 splash at (919, 809). The 1920×1080 Proton probe now captures both windows. Neither observation establishes a kernel driver requirement or explains the error.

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

The two lobby tests now preserve extra game arguments. Previously they replaced all arguments with the three endpoint settings. To repeat the video and audio comparison with DXVK on this machine, run

```sh
SA2_RENDER_NODE=/dev/dri/renderD128 tools/proton-check.sh local-lobby -nosound -windowed -ResX=1280 -ResY=720
SA2_RENDER_NODE=/dev/dri/renderD128 tools/proton-check.sh local-lobby32 -nosound -windowed -ResX=1280 -ResY=720
```

Both Proton logs recorded all seven arguments. The game files matched the respective originals byte for byte. Both controls read the directory, and both games displayed the same CodeMon error and made zero additional connections. Proton exited with 5 for Win64 and 1 for Win32. The command lines confirm delivery of the options. Whether UE3 got far enough to apply them is unknown.

There is also a protocol gap. SA2Server #39428 declares separate lobby and messenger endpoints. RestoreLobbyServerConfig calls the native GetFirstLobbyServerIP and GetFirstLobbyServerPort functions. SA2RoomSystem.StartAsClient subsequently starts a separate game connection with map, mode, battle and room data. Our [SA2R4 server](protocol.md) expects a text greeting from the replacement client. The stock transport and handshake remain unverified.

## Windows comparison

Build `make build/SA2-Startup-Check.exe` with x86_64-w64-mingw32-g++ or use the local build. Put the checker next to `SuddenAttack2.exe` in a writable copy of the **original** game folder. The Windows replacement ZIP has a different layout. On Windows 11, double-click the checker for Win64. For Win32, run `.\SA2-Startup-Check.exe --win32` in PowerShell. No Python or client configuration is needed.

The checker verifies the selected game's SHA-256 against [the two supplied copies](archives.md), tests its own temporary loopback TCP listener, then launches the original game with the lobby and messenger arguments. It observes the game for up to 30 seconds and leaves a running game open. Each run replaces `SA2-check-64.txt` or `SA2-check-32.txt` beside the checker. The report contains a hash, local port, dialog timing, process status and TCP connection count. It records no payloads. The listener closes any connection it accepts. It cannot play a match. The checker only listens on loopback. On Windows, the game itself can still use other network connections. Use an offline test machine to match the Proton runs.

On Linux, run the same Windows checker inside the isolated desktop. Omit `SA2_RENDER_NODE` for the software-rendered test. Choose the actual render node for a DXVK test.

```sh
make build/SA2-Startup-Check.exe
SA2_RENDER_NODE=/dev/dri/renderD128 tools/proton-check.sh windows-check
SA2_RENDER_NODE=/dev/dri/renderD128 tools/proton-check.sh windows-check --win32
```

### Evidence from build 00052

REA GNU objdump file headers identify the PE architectures. The launcher is a separate 32-bit program. The [archive hashes](archives.md) identify the exact game binaries.

| Executable | Architecture | REA evidence |
| --- | --- | --- |
| SuddenAttack2.exe | i386 | `ev_b5a6dddb01ead350233686b95d15e41ef52468d996f6d073f7ea4d26de83092e` |
| Win32/SA2.exe | i386 | `ev_bd065f10025e324bc14ecaf79959c462721f7b12a898253c94d89e36ab132018` |
| Win64/SA2.exe | x86-64 | `ev_9ab60fd4a4e3f971880bcdb6d5c944fdedf31b99a2eba6fadf0ca5f2b0593365` |

The following measurements come from the checker under GE-Proton11-20 with DXVK on a Radeon RX 7900 XTX. Times are one sample per build, with windows polled every 100 ms. The exit codes here are the Windows child process status. The earlier table shows the shell status from Proton.

| Game | First CodeMon Error | Game exit | Windows status | Additional TCP connections |
| --- | ---: | ---: | --- | ---: |
| Win64 | 902 ms | 5875 ms | `0xc0000005` | 0 |
| Win32 | 1101 ms | 6955 ms | `0x1` | 0 |

The Win64 [access violation](https://learn.microsoft.com/en-us/shows/Inside/C0000005) occurred after the error dialog. It does not explain why both builds displayed that dialog. Filtering each Proton loader log by the game's process ID showed MSVCR100, MSVCR120, MSVCP120, D3D9, DirectInput 8, X3DAudio, XAPOFX, Bink and PhysX extensions loading on both architectures. Neither game logged a module import error or wrote a UE3 game log.

DXVK detected the Radeon for both games. Switching from software rendering removed the earlier 32-bit Vulkan enumeration failure. Giving the private namespace a resolvable hostname removed its hostname warning. A Win64 comparison with GE-Proton9-20 also reached the same error. These changes left the connection count at zero. No supported fix for the underlying startup failure was identified. The offline environment cannot distinguish a required external service from a runtime compatibility issue.

### Windows compatibility and large address support

Both copies of Win32 SA2.exe have COFF characteristics `0x0123`. Both copies of Win64 have `0x0023`. Each includes the [large address aware flag](https://learn.microsoft.com/en-us/windows/win32/debug/pe-format#characteristics) `0x0020`. A fresh extraction of each game executable from the 7z matched the RAR sample byte for byte. No 4 GB patch was applied.

Set `SA2_WINDOWS_VERSION=win7` or `SA2_WINDOWS_VERSION=win8` on either Windows checker command above. The script asks Wine to set the version in a disposable prefix, checks the reported version before launch and stores that log separately. These are Proton compatibility profiles. Native Windows Event Viewer records remain unavailable here.

| Profile | Build | First dialog | Process exit | Status | Lobby connections |
| --- | --- | ---: | ---: | --- | ---: |
| win7 | Win32 | 1101 ms | 6959 ms | `0x1` | 0 |
| win8 | Win32 | 1101 ms | 6934 ms | `0x1` | 0 |
| win7 | Win64 | 901 ms | 5797 ms | `0xc0000005` | 0 |
| win8 | Win64 | 901 ms | 5796 ms | `0xc0000005` | 0 |

All four screenshots show the same dialog value `0x70020000`. The Windows child status and the Win64 exception address are separate observations. There is no evidence identifying the displayed value as an address. None of these four Proton logs showed a module import error or a matching Discord, Steam overlay, RTSS, ReShade or NVIDIA capture overlay DLL. Host graphics settings and runtimes were left untouched.

## Launcher and game failures

REA 6.5.0 with Ghidra 12.1.4 analyzed the supplied 32-bit `SuddenAttack2.exe`. This section covers the launcher and compares its behavior with the game processes observed in Proton.

* The launcher passes its input to `CommandLineToArgvW` and checks for three parsed elements. A bad count can lead directly to a message box titled SuddenAttack2 showing the input text. This explains the empty dialog in the no-argument GE-Proton run. The loader log showed the launcher and its runtime DLL, with no SA2.exe child observed.
* The launcher checks a build value using `SuddenAttack2.ver`. The local file contains `00052`. A file alone cannot establish what the unavailable service would have supplied.
* On a 64-bit Windows host the 32-bit launcher uses `IsWow64Process` to select Win64. The child command includes service-provided session information alongside the lobby and messenger arguments. Direct endpoint tests omit session data. The launcher uses `ShellExecuteExW` with a null working directory, which [uses the current directory](https://learn.microsoft.com/en-us/windows/win32/api/shellapi/ns-shellapi-shellexecuteinfow). It then waits for the child process.

The Windows checker now records the large address flag and selected working directory. Add `--root` to use the original game root as the child's working directory and save a separate `SA2-check-64-root.txt` or `SA2-check-32-root.txt`. The same switch works after `tools/proton-check.sh windows-check`. Both original games reproduced the CodeMon dialog in each directory. All four loopback controls passed, with zero further connections.

In five Win64 runs (default, win7, win8 and both directory comparisons), the unhandled access violation's instruction address matched a `CodeMon7.cem` frame on the same process and thread in Proton's unwind log. In all five, the address differed from `0x70020000`. The error dialog appeared several seconds before exit. The cause of that first dialog remains unknown. A matching native Windows [Application Error event 1000](https://learn.microsoft.com/en-us/troubleshoot/windows-server/performance/troubleshoot-application-service-crashing-behavior) would help compare the faulting module and exception code.

| Launcher inspection | REA evidence |
| --- | --- |
| Ghidra overview | `ev_73301e6b73983ac36f08e33794f2e1cecf842adf6540c958a907e385e67e1b03` |
| Launch input and error dialog | `ev_8a290536baea155b26b0c35c565b5c025353978971e0f462a4c759b158d0b003` |
| Build file lookup | `ev_6fc72a8c9cb2a5a9f686e9197161193a8df419d2b0431e584a8102c50ff56786` |
| Child architecture, service options and working directory | `ev_6eaaf93694876a7a06bb4bcbbaa7e520716acb7f8618c1e89233976e620be0d9` |

## Decompiling the two game executables

Both `Binaries/Win32/SA2.exe` and `Binaries/Win64/SA2.exe` matched the [build 00052 digests](archives.md). REA with Ghidra identified 21 procedures and 53 strings in the Win32 game, compared with 1,118 procedures and 637 strings in the separate launcher. A case-insensitive search of the Win32 procedure names found no matches for `WinMain`, `GuardedMain`, `FEngineLoop`, `SA2GameRoot`, `SA2Server` or `FirstLobbyServer`. Those counts describe Ghidra's inventory only. Both the Win64 overview and the Win64 GFx decompilation request timed out during REA’s automatic analysis after 330 seconds each.

Each game lists 24 named exports. REA returned a bad-instruction warning when decompiling the Win32 Scaleform GFx initializer. To check both builds independently, a read-only Ghidra pass imported each PE without automatic analysis, selected the following exports by name and attempted to disassemble and decompile each one.

| Export | Win32 | Win64 |
| --- | --- | --- |
| `Scaleform::GFx::System::Init` and `Scaleform::System::Init` | Bad instruction data in both | Bad instruction data in both |
| `GetOutermost` and `PIBGetInterface` | Bad instruction data in both | Bad instruction data in both |
| `GetStackOwnerClass` | No file bytes at exported location | No file bytes at exported location |

These are static analysis limitations. The output does not identify a runtime fault in Scaleform or an instruction to fix. The two ordinary import tables list `kernel32.dll` and `comctl32.dll`. Neither PE has file bytes covering its declared delay import directory. In the clean C: tests with redistributables, Proton recorded both ordinary DLLs loading in each game's process along with Direct3D 9, X3DAudio, PhysX Extensions and the VC++ 2010 and 2013 runtimes. No missing import was identified.

The earliest observed failure remains the CodeMon dialog on both architectures. Win32 reproduced it without the later Win64 access violation. The decompilation yielded no reliable game startup or native lobby implementation. The [script declarations](scripts.md#network-boundaries) leave packet framing and the handshake unresolved.

| Inspection | REA evidence |
| --- | --- |
| Win32 file identity | `ev_bd065f10025e324bc14ecaf79959c462721f7b12a898253c94d89e36ab132018` |
| Win64 file identity | `ev_9ab60fd4a4e3f971880bcdb6d5c944fdedf31b99a2eba6fadf0ca5f2b0593365` |
| Win32 Ghidra overview | `ev_3e6493fab73ad94f748ef02b57e968c16fdcd3c6c2949ffc7ec52a4b402c9ac9` |
| Win32 startup procedure search | `ev_65f02b4ac81edf5909a14f5c15d9dd772afb3c011045feda61e0a847374b9ecd` |
| Win32 GFx initializer | `ev_e423007a78a4455559dd4b9b4fde5c356a28e682ae58647309be68c5875b7be2` |

## Clean Proton install and legacy runtimes

7-Zip extracted all 1,134 files (9,223,374,631 bytes) from a fresh copy of build 00052 without an integrity error. A byte comparison against the existing installation found only log differences. A separate test copied the clean game into a disposable Proton C: drive and checked the path actually loaded in the Proton log.

The optional runtime test uses installers from an existing Steamworks Shared installation. It runs DirectX June 2010 and the x86 and x64 Visual C++ 2010, 2012 and 2013 installers in the new, offline prefix. Set `STEAM_REDIST_DIR` to the directory containing `DirectX` and `vcredist` if Steam is installed elsewhere. These tests use the game's bundled PhysX libraries. The system and normal Steam prefixes are unchanged.

```sh
# See the local lobby prerequisites above. Use a fresh output directory.
7z x -aos -owork/stock-windows/game-media SuddenAttack2.7z
export SA2_GAME_DIR="$PWD/work/stock-windows/game-media/SuddenAttack2"
export SA2_C_DRIVE=1
# Use your render node for DXVK, or omit this line for WineD3D.
export SA2_RENDER_NODE=/dev/dri/renderD128
SA2_STEAM_REDIST=1 tools/proton-check.sh local-lobby
```

Each C: test can use about 11 GB. The command prints the disposable run directory. Use `windows-check --root` or `windows-check --win32 --root` instead of `local-lobby` to collect the child process status. Omit `SA2_STEAM_REDIST` for the control installation.

| GE-Proton11-20 on C: | Child status | First CodeMon Error | TCP connections after control |
| --- | --- | ---: | ---: |
| Win32 | `0x1` | 1101 ms | 0 |
| Win32 with redistributables | `0x1` | 901 ms | 0 |
| Win64 | `0xc0000005` | 901 ms | 0 |
| Win64 with redistributables | `0xc0000005` | 1302 ms | 0 |

None of the four game processes logged a module import error or wrote a UE3 game log. In an additional Win64 run with the redistributables, the packaged Windows control client completed a real directory request on the local Warehouse server. A direct launch of the original Win64 executable in the same prefix, without the checker, showed the CodeMon dialog and produced zero additional TCP accepts. These results narrow the startup issue. They do not establish retail server compatibility or explain the underlying CodeMon failure.
