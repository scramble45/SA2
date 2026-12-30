"""Pair first-person radio clips with the same AnimSets as the equipped weapon."""
from pathlib import Path
from tempfile import TemporaryDirectory
import numpy as np

if __package__:
    from . import ak47, g400, models, sidearms, trg21
else:
    import ak47, g400, models, sidearms, trg21

SETS = {'M4A1': ak47.FULL_M4, 'AK47': ak47.FULL_AK, 'M16': ak47.M16_CLIPS,
        'CM901': ak47.CM901_CLIPS,
        'MP5': ak47.MP5_CLIPS, 'G400': g400.CLIPS, 'TRG21': trg21.CLIPS, **sidearms.CLIPS}
SIGNALS = ('go', 'bk', 'no', 'ok', 'hold')


def clips(pkg, weapon):
    reference = SETS[weapon][0]
    for key in SIGNALS:
        pair = []
        for sample in reference[2:4]:
            parent = pkg.exports[sample].outer
            index, = [i for i, e in pkg.exports.items() if e.outer == parent and e.kind == 'AnimSequence'
                      and pkg.properties(i)[0]['SequenceName'].lower().startswith('fp_' + key + '_')]
            props = pkg.properties(index)[0]
            if props['NumFrames'] not in (41, 46) or abs(30*props['SequenceLength'] - props['NumFrames'] + 1) > .001:
                raise ValueError('Unexpected signal timing')
            pair.append(index)
        yield key, props['SequenceName'], *pair, 1


def sidearm(archive, out, weapon, pkg, pairs):
    base = ('Knife_' if weapon == 'Gurkha' else 'Pistol_') + weapon
    path = f'- weapons and components/{base}/{base}_000_L0.psk'
    table = models.chunks(archive.read(path))
    bones = models.skeleton(table)
    selection = {}
    mesh = list(models.mesh(archive, path, selection=selection))
    weights = models.records(table, 'RAWWEIGHTS', '<f4,<u4,<u4')
    points = np.zeros((len(weights), len(bones)))
    np.add.at(points, (weights['f1'], weights['f2']), weights['f0'])
    rows = points[sidearms.vertex_order(selection)]
    if not np.allclose(rows.sum(axis=1), 1):
        raise ValueError('Invalid signal skin weights')
    root = sidearms.grip_joint(bones, weapon)
    ids = rows.argmax(axis=1).astype('u1')
    mixed = rows.max(axis=1) < 1
    blends, lookup = np.unique(rows[mixed], axis=0, return_inverse=True)
    ids[mixed] = len(bones) + lookup
    models.write(archive, out/'weapon.bin', [mesh])
    ak47.animate(archive, out, bones, pkg, pairs, set(ids), blends=blends.tolist(), helper=root)
    # RiggedWeapon reserves index 1 for the stationary gun root.
    ids = np.where(ids == root, 1, np.where(ids == 1, root, ids))
    ids.astype('u1').tofile(out/'joints.bin')


def build(archive, target):
    # The compact pistols already include gesture tracks in their main rig.
    separate = [k for k in SETS if k not in ("Anaconda", "M93R", "Deagle")]
    target.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=target) as tmp:
        for weapon in separate:
            pkg = models.Package(next(models.SOURCE.rglob(f'Anim_PC_FP_{weapon}.upk')))
            pairs = list(clips(pkg, weapon))
            out = Path(tmp)/weapon
            out.mkdir()
            if weapon in sidearms.CLIPS:
                sidearm(archive, out, weapon, pkg, pairs)
            elif weapon == 'TRG21':
                trg21.build(archive, out, clips=pairs)
            elif weapon == 'G400':
                g400.build(archive, out, clips=pairs)
            else:
                ak47.build(archive, out, weapon, full=True, override=pairs)
            frames = len((out/'motion.txt').read_text().splitlines())
            joints, rem = divmod((out/'joints.frames').stat().st_size, 48*frames)
            if rem or not 1 <= joints <= 255:
                raise ValueError('Unexpected hand signal transforms')
            print(weapon, frames, joints, (out/'joints.bin').stat().st_size, flush=True)
            if weapon not in sidearms.CLIPS:
                bank = target.parent / ('rifles' if weapon in ('M4A1', 'AK47') else '') / weapon
                if (bank/'joints.bin').read_bytes() != (out/'joints.bin').read_bytes():
                    raise ValueError('Signal rig differs from installed weapon')
        for weapon in separate:
            folder = target/weapon
            folder.mkdir(exist_ok=True)
            files = ['motion.txt', 'hands.frames', 'joints.frames']
            if weapon in sidearms.CLIPS:
                files.extend(['weapon.bin', 'joints.bin'])
            for name in files:
                (Path(tmp)/weapon/name).replace(folder/name)


if __name__ == '__main__':
    with ak47.source() as archive:
        build(archive, models.ROOT/'build/assets/signals')
