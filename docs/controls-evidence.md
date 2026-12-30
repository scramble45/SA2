# Controls and non-graphics settings in the supplied client

The original control menu exposes **43 actions across two profiles**. A 44th field for team chat is present in the player data, with an empty command and no matching button. The supplied tutorial and loading tips document several physical keys. A complete populated factory keymap and original saved volume levels remain unverified.

## Inspect the original data

Run from the project root with a [local game directory](archives.md) available.

```sh
python3 tools/controls_evidence.py
python3 tools/scripts.py --class SA2OptionDataControl --lines 155:271
python3 tools/scripts.py --class SA2OptionDataSound --lines 35:143
python3 tools/scripts.py --class SA2OptionDataGamePlay --lines 105:235
python3 tools/scripts.py --class SA2OptionDataSystem --lines 310:405
```

The first command prints JSON. It reads the actual binding command table in `SA2Game.u`, matches every field to the supplied player-option assignment script and checks the matching Scaleform control button names in `SA2OptionCBT.upk` export 5. It also lists the option variables, team label choices, tutorial prompts and mouse input events. Use `--game` to select another extracted `SA2Game` directory.

The `GameOption` configuration named by the scripts is absent from this archive. The default `SA2OptionDataControl` export 24904 includes commands but no populated `ControlProps`. Both `SA2PlayerOptionControl` and `ControlPropInfo` struct defaults at exports 6062 and 24819 have 48 zero-valued or false fields. Their contents cannot assign distinct physical keys. The scripts also support loading and saving profile values through the original game service.

### Direct key evidence

| Input | Evidence |
| --- | --- |
| W, A, S, D | Movement prompt in `Final_F5min_AIPlan.umap` export 4502. The prompt names the keys together. |
| 1 and 2 | Weapon-switch prompts at 4503 and 4504. The [loadout](loadout.md) independently confirms rifle, pistol and knife groups 1, 2 and 3. |
| 5 | Prepare C4 at 4508 and 4522. The script assigns other equipment to group 5. |
| E | RPG interaction at 4506. `Localization/Common/INT/SA2LoadingTip.int` lines 4, 15 and 20–22 also describe quick respawn, C4 defusing and capture. |
| Left and right mouse | `SeqEvent_Input` exports 5692–5694 use these names. The first two listen for left mouse, the third for either. This establishes tutorial input events. The association of primary and special fire with those buttons is inferred. |
| F7 and T | Wave Defence tips at lines 35 and 42 describe limited instant revival and Fever activation. These are mode-specific prompts. |

The other initial key choices, including crouch, walk, jump and reload, need compatibility-client defaults. A key's presence in the input vocabulary alone does not establish its factory assignment. The shared Scaleform movie `SA2Shared.SharedClasses` export 4 names mouse buttons, wheel up/down and alternate wheel inputs alongside keyboard key names.

### Original action order

The table records zero-based setting indices and the exact command suffix after `KEY UI_`. The last record of the table is a separate `KEYSAVE` command. The full JSON also includes the network field for every slot.

| Group | Slots | Command suffixes, in order |
| --- | --- | --- |
| Moving | 0–3 | `FMoveForward`, `FMoveBackward`, `FMoveLeft`, `FMoveRight` |
| Moving | 4–8 | `FLookUp`, `FLookDown`, `FLookLeft`, `FLookRight`, `FTurnBack` |
| Moving | 9–12 | `FCrouch`, `FWalk`, `FWalkToggle`, `FJump` |
| Combat | 0–3 | `FFire`, `FReload`, `FPickUpDown`, `FUsekey` |
| Combat | 4–6 | `FSpecial1`, `FSpecial2`, `FSpecial3` |
| Combat | 7–11 | `FWeapon1`, `FWeapon2`, `FWeapon3`, `FWeapon4`, `FWeapon5` |
| Combat | 12–15 | `FLastWeapon`, `FPrevWeapon`, `FNextWeapon`, `FReplaceWeapon` |
| Community | 0–1 | `FChatting`, empty team-chat entry |
| Community | 2–5 | `FRadioMsg1`, `FRadioMsg2`, `FRadioMsg3`, `FRadioMsg4` |
| Etc | 0–3 | `FStatusBoard`, `FMouseSensitivityDown`, `FMouseSensitivityUp`, `FMouseAcceleration` |
| Etc | 4–5 | `FShowHitParts`, `FLookAtMyWeapon` |
| Etc | 6–8 | `FootStepSoundAmp`, `FootStepSoundAmpDown`, `FootStepSoundAmpUp` |

`SA2OptionDataControl` lines 180–204 reserve F1 through F12. In export 5, ActionScript method 244 (`KeyInputChange`) rejects reserved keys, clears the former owner of an assigned key with value 255 and records the replacement. The two profile controls call the same preset component. The main options movie includes a warning for missing essential key assignments.

## Menu settings

`SA2Game.u` export 25305 records the data categories in this order — Handling, Control, GamePlay, Graphic, Sound, Community, Grade and Cam. The UI also has a separate quick preset movie. These are source observations. Some fields require original game services, game modes or effects.

| Category | Values and behavior |
| --- | --- |
| Handling | Original / SA1 uses horizontal 85 and vertical parameter 80. Reality / SA2 restores camera defaults, with horizontal 90 at `Default__SA2GamePlayerCamera` export 16273. `SA2OptionDataHandling` lines 41–76 defer updates while zoomed and use a separate scenario camera. |
| Quick preset | `SA2OptionCBT` export 10 pairs Original with a 4:3 resolution and SA1 audio, or Reality with a 16:9 resolution and SA2 audio. |
| Control | Each of the two profiles stores mouse sensitivity 1–100, normal/inverted Y, acceleration on/off and precision aim click/hold. `SA2PlayerInput` lines 301–316 clamp sensitivity. `MouseInverse` 1 enables inversion. `MouseAcceleration` 0 enables acceleration. `PrecisionOption` 0 means click, 1 means hold. |
| Control shortcuts | Show hit parts and enable footstep amplification use nonzero for enabled. Footstep amplification spans 1–10 with a scripted default of 5, per `SA2OptionDataControl` lines 207–271. These settings are separate from the two key profiles. |
| Gameplay | Blood, HP/ammo at aim, firing effects, shell ejection, reload indicator, automatic crosshair color on enemy aim, attachment-based crosshair, death effect and character illustration use 0 for enabled. Right/left hand is 0/1. Radio language is Korean/English. The four crosshair buttons are A through D. |
| Teammate labels | Export 24981 lists nickname/title, nickname alone, icon, rank/name/location, rank/name/kill-death ratio, all information and off, in that order. |
| Sound | Music and effects each have an enable switch and a 0–100 volume. 1 enables each bus. The game applies the slider divided by 100 and previews adjustments live. Four independent sound styles select SA2 (0) or SA1 (1) for weapons, hits received/dealt, footsteps and special kill announcements. |
| In-match sound | `SA2GFxHUD_Menu` lines 30–32 and 856–901 implement a separate 0–100 master slider. The original engine maps UI zero to a transient 0.001 gain and reads that value back as zero. |
| Community | Whispers allow everyone, friends and clan only, or nobody. Other switches cover game invites, friend requests, clan chat notifications, clan invitations and display of an SA1 rank in the profile. The last control is conditional on SA1 profile status. |
| Grade | The rating display reports 15 when the low-gore flag is active and 18 otherwise. `SA2OptionDataGrade` exposes it as a display value. |
| Cam | Capture frame-rate choices 25, 30 and 60 map to `CamFrame25`, `CamFrame30` and `CamFrame60` in export 24743. They apply to recording. |

The supplied Scaleform movies provide component initialization values before saved settings arrive. Export 6 initially selects crosshair A, reload display on and death effect off. Export 4 initially selects allow/on for its binary community controls. Export 11 sets both volume sliders to zero with neither on/off radio selected. Export 5 also initializes its sensitivity slider to zero even though its minimum is one. The latter values are placeholders and provide no reliable evidence of factory volume or sensitivity. Initial radio selections are weaker evidence than the explicit scripted footstep default.
