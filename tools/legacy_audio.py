#!/usr/bin/env python3
"""Export the supplied SA1-style effects for the compatibility client's four sound switches."""

import argparse
from pathlib import Path

if __package__:
    from . import level, sfx
    from .loadout_audio import cue_waves
else:
    import level
    import sfx
    from loadout_audio import cue_waves


ROOT = Path(__file__).resolve().parents[1]


def cues():
    """Yield bank suffix, cue suffix and the mixer's playback keys in variant order."""
    for key, cue in [('shot', 'AR_M4A1_Fire_1p'), ('near', 'AR_M4A1_Fire_3p'),
                     ('cm901-shot', 'AR_CM901_Fire_1p'), ('cm901-near', 'AR_CM901_Fire_3p'),
                     ('mp5-shot', 'SMG_MP5_Fire_1p'), ('mp5-near', 'SMG_MP5_Fire_3p'),
                     ('usp-shot', 'PT_USP45_Fire_1p'), ('usp-near', 'PT_USP45_Fire_3p'),
                     ('knife-slash', 'KN_Kurkha_Fire_L'), ('knife-stab', 'KN_Kurkha_Fire_R')]:
        yield 'Weapon', cue, [key]
    for key, cue in [('hurt', 'Damage'), ('hit', 'Hit'), ('kill', 'Kill'), ('knife-hit', 'KnifeHit')]:
        yield 'Char_Hit', 'Bullet_' + cue, [key + '1', key + '2']
    for surface in ('Clay', 'Glass', 'Metal', 'Snow', 'Stone', 'Water', 'Wood'):
        yield 'Char_Footstep', surface + '_01', [f'step{surface}0', f'step{surface}1']
    for voice, prefix in [('Male', ''), ('Female', 'female-')]:
        stem = 'Common_' + voice + '_'
        for count in range(2, 9):
            key = f'{count}Kill'
            yield 'UI_KillCombo', stem + key, [prefix + key]
            if count in (6, 7):
                yield 'UI_KillCombo', stem + key + '_2', [prefix + key + '-alt']
        yield 'UI_KillCombo', stem + 'HeadShot', [prefix + 'Headshot']
        yield 'UI_KillCombo', stem + 'knifeshot', [prefix + 'Knifeshot']


def sources(content):
    directory = content / 'SA-RE/SA2_Snd/Snd_Styleset'
    bank = None
    for suffix, cue, keys in cues():
        stem = 'SA2_Styleset_' + suffix
        if bank is None or bank.stem != stem:
            bank = level.Package(directory / (stem + '.upk'))
        path = f'{stem}.{stem}_{cue}_Cue'
        waves = cue_waves(bank, path)
        if len(waves) != len(keys):
            raise ValueError(f'Unexpected wave count for {path}')
        # A hit cue has unsuffixed and _2 variants. Keep the former first.
        waves.sort(key=lambda name: name.endswith('_2_Wav'))
        for key, wave in zip(keys, waves):
            yield 'sa1-' + key, bank, wave


def build(content, output):
    out = output / 'audio'
    out.mkdir(parents=True, exist_ok=True)
    manifest = []
    for key, bank, wave in sources(content):
        sfx.save(out / (key + '.wav'), sfx.sound(bank, wave))
        manifest.append(f'{key} {bank.stem} {wave}')
    (out / 'legacy.txt').write_text('\n'.join(manifest) + '\n', encoding='ascii')
    print(f'Exported {len(manifest)} stereo SA1 effects to {out}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=level.DEFAULT_MAP.parents[2])
    parser.add_argument('--output', type=Path, default=ROOT / 'build/assets')
    args = parser.parse_args()
    build(args.content, args.output)
