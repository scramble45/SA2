# Sound restoration

`python3 tools/sfx.py` reads the supplied PC SoundNodeWave data, checks the UE3 bulk offsets and durations and decodes Ogg streams with FFmpeg. Playback uses the owner's local recordings, including music from BGM.upk. No audio downloads are required. Generated tracks stay in the ignored build folder.

* SA2LobbySound export 1 links Lobby_Bgm to BGM export 43, a loop through node 54 to the stereo wave at 69. Resultpage_Winbgm, Losebgm and Drawbgm point to the three result cues. The room picker uses the gameroom_01 recording. The association of that recording with this particular screen is a reconstruction choice.
* SA2_Weapon_M4A1 export 12 uses an unspatialized random node with three references to each first-person recording. Export 11 mixes two mono sources for other players with attenuation between 100 and 2,000 units and a 150 ms delay on the far branch. The mixer approximates the distance curves and stereo pan. Reload uses four original clips timed to the [M4A1 animation](models.md).
* The 13 multiplayer sound sublevels supply placed emitters. Warehouse has seven referenced cues and nine inline ambient actors. The extractor resolves their positions, radii, sound slots, wave variants and some mixer and delay values. The runtime selects variants per source and approximates looping. It does not implement every mixer branch, reverb volume, pitch randomization, obstruction or low-pass curve.
* [Surface-specific footsteps](surfaces.md) use local sway or remote animation events and combine movement and equipment sounds. Unclassified surfaces default to stone. Firearm impacts use the physical material lookup described in the surface notes. [Sidearms](loadout.md) have separate equip, fire, impact and reload samples. Announcer, damage and combination callouts use the supplied English, female and male sets. Playback levels and trigger choices are estimates. The original game remains unavailable for an audible A/B test.

The playback test runs the actual mixer into memory on SDL's dummy device. It checks signal energy, left and right placement, distance cutoff, loading all 16 Warehouse emitters and muting. It cannot verify the user's sound device or prove perceptual equivalence.

### Common character and radio variants

The supplied Engine.u sets `Default__SoundNodeRandom.bRandomizeWithoutReplacement` to true. The English male and female Char and Radio packages use equal weights with no override on all 62 random nodes. The client shuffles each voice cue independently, sharing its remaining choices across speakers. The exact pool lifetime across map changes is unverified. The six- and seven-kill announcer variants are separate cues and retain their previous selection logic.

Run `python3 tools/callouts.py` after the base sound export. The cue graph supplies 12 male and eight female death sounds, five male and nine female damage sounds, and three male and four female jump sounds. The first three jump and damage clips for each voice remain in the base bank. The client discovers the available variants at runtime so existing installations can still use their shorter sets.

### Team deathmatch announcer

The English properties of SA2SystemVoiceTDMPackage.Red and Blue point to SystemVoice_Tdm. Each side has one WinnerKillcount and one Draw wave. The win and defeat random nodes import three equally weighted waves each from SystemVoice_Bomb. Run `python3 tools/callouts.py` to export all 16. Older banks keep the result music without the new voices.

The match start cue and the spoken round briefing have independent playback channels. Red and Blue briefings start 250 ms after the round begins and keep playing as footsteps and gunfire reuse the 63 effects channels. Returning to the menu, changing maps or playing the result clears the briefing. The mixer test compares the output sample by sample with the original team and Bomb Mission briefings while repeatedly filling the effects pool.

SA2GFxHUD_TopScoreBar.UpdateAutoVoice checks the local team's score against GoalScore minus 20. The replacement plays the encouragement once per round when alive, waiting for the initial briefing to finish. The original per-event cooldown configuration is unknown. SA2PlayerController.ClientFinalRoundEnded schedules sound and text together. We use the one-second GetRoundResultDelay fallback because the configured RoundResultDelay was unavailable. The six-second intermission remains a server choice.

### Bullet flybys

SA2WeaponAttachment.ThirdPersonFireBulletWhip and CheckBulletWhip exclude first-person fire and teammates. The M4A1, M16, AK47 and USP45 attachments reference SA2_Weapon_Flyby_Random_Cue. Gurkha does not. SA2PlayerController.CheckBulletWhip projects the view target's center plus the default 44-unit eye height onto a forward ray from the shooter's center. The server checks level geometry up to that projection and uses the actual shot direction after spread. This approximates UE3 FastTrace using the replacement collision boxes.

The cue uses 19 equally weighted waves with attenuation radii 150 and 300. The modulator inherits pitch 0.95 to 1.05 and minimum volume 0.95 from Engine.u and overrides maximum volume to 1.2. The client interpolates the stereo samples for pitch changes. The overall mix gain and stereo panning are estimates.

### Kill announcements

The mixer test checks all 15 HUD award choices for both English voice groups and both sound styles. In `SA2PawnKillVoice.upk` exports 1 and 3, the two styles share First Blood, Revenge, Come Back and Flash Zoom. Multi Kill uses the three-kill cue. SA2GFxHUD_KillEvent lines 70–108 combine nearby events and give a combo priority over revenge. SA2Game lines 376–381 consume revenge against the specific player who killed you. A new bot taking a vacated slot cannot inherit that identity.

SA2TeamGame lines 380–397 also schedule a team event two seconds later. The supplied SA2AutoVoiceSystem lines 571–618 have no cue for `AVT_DoMultiKill` and return None for it. We leave this event silent. The individual HUD announcement still plays.

### 3Supply Bomb Mission

Run `python3 tools/bomb_audio.py` after the base audio export. The optional bank contains 36 English recordings from SA2SystemVoiceBombGamePackage and three effects resolved through BOMB_UI. The game switches from the first briefing to a later-round pool. A team one win short hears the match-point cue instead (SA2TeamPlayerController lines 367–443). A plant triggers that team's C4Planted voice. Ordinary and final results use distinct win and defeat pools (SA2PlayerController lines 2908–2948). The one-second result delay and playback levels are estimates.

SA2WeapC4_Proj lines 173 and 214–245 schedule a beep after one second, then intervals of 2, 1, 0.5, 0.25 and 0.15 seconds as the fuse passes 20, 10, 5 and 2.5 seconds. The client follows the authoritative fuse and skips missed beeps after a network stall. Both beep and standard-kit uninstall cues have 100–2300 unit attenuation. The client samples pan and attenuation at sound start. Defuse audio stops individually on cancellation, death or completion.

Neither English team group supplies BombGame_C4Defused. The completion effect comes from SA2BombGameSound.Ingame_BOMB_Defused. Round-specific music from the referenced Bomb package was unavailable in the extracted content. The client retains the existing end-of-match music.
