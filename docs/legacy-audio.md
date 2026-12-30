# SA1 sound styles

The supplied SA2 client contains alternate SA1 recordings for all four [sound style settings](controls-evidence.md). The exporter reads 39 original cue graphs in the four packages under `SA2Game/Content/SA-RE/SA2_Snd/Snd_Styleset`. It selects the effects relevant to the M4A1, USP45 and Gurkha loadout. The result is 50 distinct wave exports.

## Build and verify

After [extracting the client](archives.md), run these commands with Python, NumPy and FFmpeg available.

```sh
python3 tools/legacy_audio.py
python3 tests/test_legacy_audio.py -v
```

The default input is `work/SuddenAttack2/SA2Game/Content`. Use `--content` to select a different extracted Content directory. The default output is `build/assets`. Use `--output` to select a different asset root.

The exporter creates `audio/legacy.txt` and `audio/sa1-*.wav` under that root. Each manifest line names the playback key, package stem and original `SoundNodeWave` export, separated by spaces. The playback file is the key with a `.wav` extension. It contains signed 16-bit stereo PCM at 44,100 Hz. The existing [loadout](loadout.md) and base sound manifests remain independent.

Tests compare the mixer keys against the original weapon, character and kill-voice archetypes, check the manifest against the original wave names and compare the decoded duration with each wave's metadata within 30 ms. They also check both channels for signal. Checks requiring the local packages or exported audio are skipped when those inputs are missing.

## Playback keys

`SA2OptionDataSound` lines 116–142 use 1 for SA1 and 0 for SA2. A preset changes all four settings together. A missing alternate cue falls back to the corresponding base sound. The table omits the common `sa1-` prefix. Case matters.

| Setting | Bank after `SA2_Styleset_` | Playback keys | Files |
| --- | --- | --- | ---: |
| `SoundStyleGun` | `Weapon` | `shot`, `near`, `usp-shot`, `usp-near`, `knife-slash`, `knife-stab` | 6 |
| `SoundStyleShot` | `Char_Hit` | `hurt`, `hit`, `kill`, `knife-hit`, each followed by 1 or 2 | 8 |
| `SoundStyleFoot` | `Char_Footstep` | `step` followed by Clay, Glass, Metal, Snow, Stone, Water or Wood and then 0 or 1 | 14 |
| `SoundStyleKill` | `UI_KillCombo` | `Headshot`, `Knifeshot`, `2Kill` through `8Kill`, `6Kill-alt`, `7Kill-alt`, each with an additional `female-` version | 22 |

The exporter preserves the decoded recordings. Playback gain, spatialization, attenuation, event priority and variant selection belong to the mixer. The following details describe the original assets and scripts.

### Weapon fire

`SA2Weapon` lines 1070–1096 read the local style setting. The first-person `FireAnimData.SoundSA1Style` entries in `SA2Weapon_M4A1` export 127, `SA2Weapon_USP45` export 25 and `SA2Weapon_Gurkha` export 23 select cues 19, 42 and 27–28 respectively. The original Gurkha cue names use `Kurkha` and the corresponding wave names use `kurkha`.

`SA2WeaponAttachment` lines 508–529 use `FireSound3PSA1Style` for remote players. The corresponding attachment exports 129, 27 and 25 select cues 20, 43 and 27–28. Both remote firearms have one recording with attenuation radii 100 and 2,000 Unreal units. Both knife attacks reuse their local recordings with radii 100 and 128. The local M4A1 cue specifies a volume multiplier of 1.3. The alternate bank does not supply replacement reload, draw or dry-fire effects for these weapons.

### Hit feedback

`SA2PawnSoundGroup` lines 202–376 choose the sound according to the attack and listener. `SA2PlayerController` lines 5429–5488 apply the recipient's `SoundStyleShot` setting. In `SA2PawnSoundGroup_Basic_Male` export 2, the nested `HitSound` fields identify the following choices.

| Event | Shooter | Victim |
| --- | --- | --- |
| Rifle body hit | `hit` | `hurt` |
| Pistol body hit | `hit` | No alternate PTHit entry |
| Melee body hit | `knife-hit` | `knife-hit` |
| Head hit or lethal hit from these weapons | `kill` | `kill` |

The unrelated listener's rifle damage cue 1 references the same two wave exports as damage cue 2. Cues 3–5 cover the remaining three pairs. Each of the four pairs has an unsuffixed recording and a second recording ending in `_2_Wav`.

### Footsteps

`SA2Pawn` lines 2384–2405 select `Footstep.SoundSA1Style` when enabled. Both `SA2PawnSoundGroup_Basic_Male` export 2 and `SA2PawnSoundGroup_Basic_Female` export 1 contain 13 material entries. Seven use their namesake cues. Fabric, Plastic and Rubber use Stone. StagnantWater uses Water. Ice and Flesh have no assigned footstep in either style. Each cue has two recorded variants.

### Kill announcements

`SA2PawnKillVoice` exports 1–4 map female and male local and English voice groups to the same two sets of SA1 cues. Use `sa1-female-Headshot` for the female headshot announcement and `sa1-Headshot` for the male one. FirstBlood, Revenge, ComeBack and FlashZoom still reference original SA2 recordings in the SA1 fields.

`SA2Game` lines 336–363 select a 50/50 variant for levels 6 and 7, then use level 8 for every higher level. The `-alt` recordings correspond to Fantastic Kill and Crazy Kill. `SA2GFxHUD_KillEvent` lines 70–157 collect events for two ticks, prioritize First Kill and higher multikills ahead of individual attack types, and check for a missing alternate before playback.

Inspect any of these line ranges with the local script reader.

```sh
python3 tools/scripts.py --class SA2OptionDataSound --lines 116:142
python3 tools/scripts.py --class SA2WeaponAttachment --lines 508:529
python3 tools/scripts.py --class SA2PlayerController --lines 5429:5488
python3 tools/scripts.py --class SA2Pawn --lines 2384:2405
python3 tools/scripts.py --class SA2GFxHUD_KillEvent --lines 70:157
```

### Multiplayer award timing

The server tracks the killer's last kill in 60 Hz simulation ticks. The original `SA2Game.Killed` compares real times strictly below three seconds. The simulation uses fewer than 180 ticks. A death resets the chain, sets a new revenge target for an opponent kill, and increments the consecutive death count. Three deaths qualify the next kill for Come Back. A kill resets that count. The first credited kill belongs to the whole match. Knife Shot requires a melee headshot in `GetKillDescription`. Wall Shot is recorded independently and has no corresponding HUD PlayIndex or dedicated voice.

The `KA1` client collects descriptions for 0.2 seconds after the latest event, approximating two ticks of the original movie's 0.1-second TickInterval. First Blood takes priority, followed by the highest multikill, Revenge, Flash Zoom, Come Back, Knife Shot and Head Shot. Flash Zoom has a graphic and voice but requires a scoped sniper weapon that is still missing. The badge lasts 1.5 seconds. Scale and fade curves are estimates. Run `python3 tools/menu_details.py` for the additional original sprites. Older packs use text for the missing graphics.
