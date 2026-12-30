"""Export the English character, team radio and kill announcer wave variants."""
from collections import Counter
from pathlib import Path
import re

if __package__:
    from . import level, models, sfx
else:
    import level, models, sfx


def sources(content):
    root = content / 'SA2_Snd/Snd_Original'
    for sex in ('Male', 'Female'):
        for prefix in ('Radio', 'Char', 'KillCombo'):
            bank = level.Package(next(root.rglob(f'{prefix}_Common_{sex}.upk')))
            for e in bank.exports.values():
                if e.kind != 'SoundNodeWave':
                    continue
                key = e.name.split(sex+'_')[-1]
                key = re.sub(r'(_0\d)?_wav$', '', key, flags=re.I)
                if prefix == 'Char' and key not in ('Grenade', 'Smoke', 'Flash', 'Dead', 'FallDamage'):
                    continue
                yield sex[0] + '-' + key, bank, e.name
    for bank_name in ('G400', 'S402', 'F401'):
        bank = level.Package(next(root.rglob('SA2_Weapon_'+bank_name+'.upk')))
        for e in bank.exports.values():
            if e.kind == 'SoundNodeWave':
                key = re.sub(r'(_0\d)?_wav$', '', e.name.split(bank_name+'_')[-1], flags=re.I)
                yield bank_name + '-' + key.lower(), bank, e.name


def build(content, out):
    counts = Counter()
    lines = []
    for key, package, wave in sources(content):
        counts[key] += 1
        name = f'call-{key}-{counts[key]}'
        sfx.save(out / (name+'.wav'), sfx.sound(package, wave))
        lines.append(f'{name} {package.stem} {wave}')
    for sex in 'MF':
        for row in 'ZXCV':
            for slot in range(1, 7):
                if not counts[f'{sex}-{row}_{slot}']:
                    raise ValueError('Incomplete radio set')
        if not counts[sex+'-Revenge']:
            raise ValueError('Missing revenge voice')
    (out/'callouts.txt').write_text('\n'.join(lines)+'\n', encoding='ascii')
    print(len(lines), 'callout clips from', len(counts), 'events')


if __name__ == '__main__':
    build(models.SOURCE, Path('build/assets/audio'))
