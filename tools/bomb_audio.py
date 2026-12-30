"""Resolve English Bomb Mission voices and objective effects from the supplied packages."""
from collections import Counter
from pathlib import Path

if __package__:
    from . import level, loadout_audio, models, sfx
else:
    import level, loadout_audio, models, sfx


def sources(content):
    def package(name):
        return level.Package(next(content.rglob(name + '.upk')))

    voices = package('SA2SystemVoiceBombGamePackage')
    bank = package('SystemVoice_Bomb')
    for i, team in voices.exports.items():
        if team.name not in ('Red', 'Blue'):
            continue
        fields = loadout_audio.tagged(voices, i, 'English')
        for event in ('Briefing', 'Briefing_2', 'MatchPoint', 'C4Planted',
                      'Win', 'Defeat', 'FinalWin', 'FinalDefeat'):
            field = 'AutoVoice_WinnerRoundCountNotice' if event == 'MatchPoint' else 'BombGame_' + event
            cue = voices.path(fields[field])
            for wave in loadout_audio.cue_waves(bank, cue):
                yield 'Bomb-' + team.name + '-' + event, bank, wave

    ui, c4 = package('BOMB_UI'), package('SA2_Weapon_C4')
    kit, sounds = package('SA2Weapon_C4Base'), package('SA2BombGameSound')
    for key, source, export, field in [('Beep', kit, 20, 'BeepSound'),
                                        ('Uninstall', kit, 18, 'UninstallSound'),
                                        ('Defused', sounds, 1, 'Ingame_BOMB_Defused')]:
        cue = source.path(source.properties(export)[0][field])
        (name, wave), = loadout_audio.cue_sources(ui, cue)
        yield 'Bomb-' + key, {ui.stem: ui, c4.stem: c4}[name], wave


def build(content, out):
    counts = Counter()
    lines = []
    for event, bank, wave in sources(content):
        counts[event] += 1
        key = f'call-{event}-{counts[event]}'
        sfx.save(out / (key + '.wav'), sfx.sound(bank, wave))
        lines.append(f'{key} {bank.stem} {wave}')
    (out / 'bomb.txt').write_text('\n'.join(lines) + '\n', encoding='ascii')
    print(len(lines), 'Bomb Mission clips from', len(counts), 'events')


if __name__ == '__main__':
    build(models.SOURCE, Path('build/assets/audio'))
