"""Export compact first-person pistol rigs and their original radio gestures."""
from pathlib import Path
from tempfile import TemporaryDirectory

if __package__:
    from . import ak47, hand_signals, loadout_audio, models, sfx, sidearms
else:
    import ak47, hand_signals, loadout_audio, models, sfx, sidearms

WEAPONS = {'DesertEagle': 'Deagle', 'Anaconda': 'Anaconda', 'B93R': 'M93R'}


def audio(weapon, pkg, source, out):
    archetype, remote = {'DesertEagle': (63, 11), 'Anaconda': (25, 14), 'B93R': (26, 9)}[weapon]
    bank = models.Package(next(models.SOURCE.rglob(f'SA2_Weapon_{weapon}.upk')))
    dry = models.Package(next(models.SOURCE.rglob('SA2_Weapon_Anaconda.upk')))
    data = models.Package(next(models.SOURCE.rglob(f'SA2Weapon_{weapon}.upk')))
    spec = loadout_audio.settings(data, archetype)
    for key, package, cue in [('shot', bank, spec['fire'][0]['cue']), ('dry', dry, spec['dry'])]:
        wave, = loadout_audio.cue_waves(package, cue)
        sfx.save(out / (key + '.wav'), sfx.sound(package, wave))
    for wave in loadout_audio.cue_waves(bank, bank.path(remote)):
        key = 'far' if '_far_' in wave.lower() else 'near'
        sfx.save(out / (key + '.wav'), sfx.sound(bank, wave))
    # Use the production animation set. Deagle also contains a parallel TEST set.
    exports = {name: gun for _, name, gun, _, _ in sidearms.CLIPS[source]}
    for key, action in zip(('equip', 'reload', 'empty-reload'), [spec['equip'], *spec['reload']], strict=True):
        clip = loadout_audio.timed_clip(pkg, bank, action, export=exports[action['sequence']])
        sfx.save(out / (key + '.wav'), clip)


def build(archive, target):
    target.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=target) as tmp:
        for weapon, source in WEAPONS.items():
            out = Path(tmp) / weapon
            out.mkdir()
            pkg = models.Package(next(models.SOURCE.rglob(f'Anim_PC_FP_{source}.upk')))
            # The rig player times prefire and recovery separately.
            clips = [('postfire' if 'postfire' in name.lower() else action, name, gun, arm, stride)
                     for action, name, gun, arm, stride in sidearms.CLIPS[source]]
            clips.extend(hand_signals.clips(pkg, source))
            hand_signals.sidearm(archive, out, source, pkg, clips)
            sidearms.weapon_model(archive, pkg, 'Pistol', source, out, held_only=True)
            audio(weapon, pkg, source, out)
            frames = len((out / 'motion.txt').read_text().splitlines())
            bones, remainder = divmod((out / 'joints.frames').stat().st_size, 48 * frames)
            ids = (out / 'joints.bin').read_bytes()
            if remainder or max(ids) >= bones:
                raise ValueError(f'Invalid {weapon} skin')
            print(weapon, frames, bones, len(ids))
        for file in Path(tmp).glob('*/*'):
            destination = target / file.relative_to(tmp)
            destination.parent.mkdir(exist_ok=True)
            file.replace(destination)


if __name__ == '__main__':
    with ak47.source() as archive:
        build(archive, models.ROOT / 'build/assets/pistols')
