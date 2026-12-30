# SA2 client

Use the x86-64 package for your operating system. The downloads contain the replacement client and launcher. You need the matching `SA_Gamefiles.7z` separately and Python 3.11 or newer on your PATH. Linux also needs an SDL2 runtime and OpenGL drivers. Windows includes SDL2.

1. Extract the current game data into an empty game folder. Verify that it contains `build/assets/preview/ak47.bin` and `build/assets/soldier-materials.bin`. If only the materials are missing, extract the separate `SA_CharacterMaterials.7z` update into the same folder to restore hair and eyelash transparency, skin and eye shading.
2. Extract the client into the **same folder**. The launcher goes alongside the `build` directory. The executable goes inside `build`, beside `assets`.
3. If you already have `build/master.cfg`, keep it. Otherwise copy `master.example.cfg` to `build/master.cfg`. On Windows check that it has no extra `.txt` suffix.
4. Enter the host provided by the server operator. For Fly, use the same hostname in both fields. Replace the sample player name with up to 16 letters, digits, underscores or hyphens.

```ini
ip=YOUR_APP.fly.dev
port=7443
tls_name=YOUR_APP.fly.dev
name=Alex
```

Run `play.cmd` on Windows or `./play.sh` on Linux. Choose **Normal Battle** to see matches. Click a room to join, or choose **Create Room**, select a map, enter a room name and click **Start**. Your friends can join from the room list. Press Esc for match options or to leave.

A private local match needs a separate server executable. Keep the data, saved settings and private configuration in place when upgrading just the client.
