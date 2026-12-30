# SA2 client

Both clients connect directly to your server without Python. Windows 11 x64 includes the system libraries needed by the Windows client. Keep the supplied SDL2.dll next to the EXE. Linux needs SDL2, OpenGL drivers, libcurl and system CA certificates.

1. Extract the separately supplied `SA_Gamefiles.7z` into an empty game folder.
2. Extract the **entire** client ZIP or tarball into the same folder. Allow the two `build` folders to merge. When upgrading, keep your existing assets, settings and `master.cfg`. If you have older game data without `soldier-materials.bin`, extract the separate `SA_CharacterMaterials.7z` update there too.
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
      preview/ak47.bin
      soldier-materials.bin
      ...
```

Double-click **build/sa2-client.exe** or **play.cmd** on Windows. Run **./play.sh** on Linux. Choose **Normal Battle** to see matches. Click a room to join, or choose **Create Room**, select a map, enter a room name and click **Start**. Press Esc for match options or to leave.

If the client fails to start, check `build/sa2-client.log`. To test the configured server without loading a map, run `play.cmd --check-server` on Windows or `./play.sh --check-server` on Linux. A successful check writes `SA2R4 directory OK` to the log. For a trusted LAN, set `ip` to the server address, use port 7450 and leave `tls_name=` empty. Hosting requires a separate server executable.
