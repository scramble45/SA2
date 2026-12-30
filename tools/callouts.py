"""Export the English character, team radio and kill announcer wave variants."""
from collections import Counter
from pathlib import Path
import re

if __package__:
    from . import level, loadout_audio, models, sfx
else:
    import level, loadout_audio, models, sfx


def team_voices(content):
    """Resolve the team archetypes, including imported wave leaves of TDM cues."""
    teams = level.Package(next(content.rglob('SA2SystemVoiceTDMPackage.upk')))
    tdm = level.Package(next(content.rglob('SystemVoice_Tdm.upk')))
    bomb = level.Package(next(content.rglob('SystemVoice_Bomb.upk')))
    banks = {bank.stem.casefold(): bank for bank in (tdm, bomb)}
    cues = {e.name: i for i, e in tdm.exports.items() if e.kind == 'SoundCue'}
    for index, team in teams.exports.items():
        if team.name not in ('Red', 'Blue'):
            continue
        props = loadout_audio.tagged(teams, index, 'English')
        for action in ('Win', 'Defeat', 'Draw', 'Cheer'):
            field = 'AutoVoice_WinnerKillCountCheerUp' if action == 'Cheer' else 'TDM_' + action
            package, name = teams.path(props[field]).split('.')
            if package.casefold() != tdm.stem.casefold():
                raise ValueError(f'Unexpected team cue bank {package}')
            node = tdm.properties(cues[name])[0]['FirstNode']
            leaves = [node]
            if tdm.exports[node].kind == 'SoundNodeRandom':
                settings = tdm.properties(node)[0]
                leaves = [i for i, in level._array(settings['ChildNodes'], 'i')]
                if list(level._array(settings['Weights'], 'f')) != [(1.,)] * len(leaves):
                    raise ValueError(f'Unexpected weights on {name}')
            for leaf in leaves:
                source, wave = tdm.path(leaf).split('.')
                yield 'TDM-' + team.name + '-' + action, banks[source.casefold()], wave


def sources(content):
    yield from team_voices(content)
    root = content / 'SA2_Snd/Snd_Original'
    info = level.Package(next(content.rglob('ImpactInfos.upk')))
    bank = level.Package(next(root.rglob('SA2_Weapon_ImpactEffect.upk')))
    def bullets(index):
        return {p['MaterialType']: info.path(p['Sound']).split('.')[-1]
                for p in loadout_audio.tagged(info, index, 'ImpactEffects', array=True)
                if p['Sound'] and p['MaterialType'] != 'MMO'}
    rifle = bullets(2)
    if rifle != bullets(9) or len(rifle) != 12:
        raise ValueError('Rifle and pistol impact sets differ')
    for material, cue in rifle.items():
        for wave in loadout_audio.cue_waves(bank, bank.stem + '.' + cue):
            yield 'Bullet-' + material, bank, wave
    for material, cue in bullets(8).items():
        if material != 'Water':  # Shared with StagnantWater
            for wave in loadout_audio.cue_waves(bank, bank.stem + '.' + cue):
                yield 'Knife-' + material, bank, wave
    flyby = level.Package(next(root.rglob('SA2_Weapon_Flyby.upk')))
    waves = loadout_audio.cue_waves(flyby, 'SA2_Weapon_Flyby.SA2_Weapon_Flyby_Random_Cue')
    if len(waves) != 19:
        raise ValueError('Unexpected bullet flyby bank')
    for wave in waves:
        yield 'Flyby', flyby, wave
    for sex in ('Male', 'Female'):
        for prefix in ('Radio', 'Char', 'KillCombo'):
            bank = level.Package(next(root.rglob(f'{prefix}_Common_{sex}.upk')))
            for e in bank.exports.values():
                if e.kind != 'SoundCue':
                    continue
                key = re.sub(r'(_\d{2})?_cue$', '', e.name.split(sex+'_')[-1], flags=re.I)
                if prefix == 'Char' and key not in ('Grenade', 'Smoke', 'Flash', 'Dead',
                                                    'FallDamage', 'Jump', 'Damage', 'Stay'):
                    continue
                for wave in loadout_audio.cue_waves(bank, bank.stem + '.' + e.name):
                    yield sex[0] + '-' + key, bank, wave
    for bank_name in ('G400', 'S402', 'F401'):
        bank = level.Package(next(root.rglob('SA2_Weapon_'+bank_name+'.upk')))
        for e in bank.exports.values():
            if e.kind == 'SoundNodeWave':
                key = re.sub(r'(_0\d)?_wav$', '', e.name.split(bank_name+'_')[-1], flags=re.I)
                yield bank_name + '-' + key.lower(), bank, e.name


def build(content, out):
    counts = Counter()
    lines = []
    # Base packs already contain the first three jump and damage variants.
    base = {row.split()[2]: row.split()[0] for row in (out/'clips.txt').read_text().splitlines()}
    shared = {'M-Jump': 'jump', 'F-Jump': 'femaleJump', 'M-Damage': 'pain', 'F-Damage': 'femalePain'}
    for key, package, wave in sources(content):
        counts[key] += 1
        name = f'call-{key}-{counts[key]}'
        if key in shared:
            name = shared[key] + str(counts[key])
            if counts[key] <= 3:
                if base.get(wave) != name:
                    raise ValueError(f'Base voice mismatch for {wave}')
                continue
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
