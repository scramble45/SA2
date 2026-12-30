"""Bake UE3 third-person firing offsets relative to each clip's first key."""
from pathlib import Path

import numpy as np

if __package__:
    from . import models, secondary, sidearms
else:
    import models, secondary, sidearms


def poses(pkg, rig, rigid, index):
    bones, helper, socket, parts, order = rig
    name = pkg.properties(index)[0]['SequenceName']
    duration, rotations, locations = models.raw_tracks(pkg, index, name, bones)
    if len(rotations) > 2 and abs(duration * 30 - len(rotations) + 1) > .001:
        raise ValueError(f'Unexpected frame rate for {name}')
    for r, t in zip(rotations, locations, strict=True):
        posed = {path: sidearms.skin_body(part, r, t) for path, part in parts.items()}
        weapon_r = r[helper] @ socket[:, :3]
        weapon_t = t[helper] + r[helper] @ socket[:, 3]
        yield np.concatenate([posed[path][ids] for path, ids in order] +
                             [rigid @ weapon_r.T + weapon_t]), weapon_r, weapon_t


def export(pkg, rig, rigid, category, target, count, clips, *, write_socket):
    target.parent.mkdir(parents=True, exist_ok=True)
    sockets = []
    with target.with_suffix('.tmp').open('wb') as stream:
        for stance in ('', 'Sit_'):
            # The crouched firing clip uses a different leg stance than ready.
            # Apply its motion relative to its own first key so feet stay planted.
            name = f'W_{stance}Fire_{category}'
            frames, rotations, positions = zip(*poses(pkg, rig, rigid, clips[name]))
            if write_socket:
                # Rotate in character space about WeaponPoint, independent of mesh topology.
                # One PT track serves all five sidearms, including the Magnum.
                turn = np.stack(rotations) @ np.linalg.inv(rotations[0])
                shift = np.stack(positions) - positions[0]
                socket = np.concatenate((turn, shift[:, :, None]), axis=2).astype('<f4')
                if not np.isfinite(socket).all():
                    raise ValueError(f'Invalid weapon socket in {name}')
                sockets.append(socket)
            if len(frames) != count:
                raise ValueError(f'Unexpected key count for {name}')
            delta = np.rint((np.stack(frames) - frames[0]) * 64)
            if not np.isfinite(delta).all() or abs(delta).max() >= 32768:
                raise ValueError(f'Invalid firing pose in {name}')
            delta.astype('<i2').tofile(stream)
    target.with_suffix('.tmp').replace(target)
    if sockets:
        path = target.with_suffix('.socket')
        np.stack(sockets).tofile(path.with_suffix('.socket.tmp'))
        path.with_suffix('.socket.tmp').replace(path)


def build(archive_path, content, assets):
    with models.source(archive_path) as archive:
        rifle = np.concatenate([batch[:, :3] for part in ('Upper', 'Barrel', 'Stock', 'Magazine')
                                for _, batch in models.mesh(archive, models.RIFLE.format(part))])
        path = '- weapons and components/Pistol_USP45/Pistol_USP45_000_L0.psk'
        size = sum(len(batch) for _, batch in models.mesh(archive, path))
        pistol = np.fromfile(assets / 'USP45/weapon.frames', '<f4', size * 3).reshape(size, 3)
        with (assets / 'Magnum/weapon.bin').open('rb') as model:
            count, width, height = models.BATCH.unpack(model.read(models.BATCH.size))
            model.seek(width * height * 3, 1)
            magnum = np.fromfile(model, '<f4').reshape(count, 8)[:, :3]
        for gender in ('Male', 'Female'):
            pkg = secondary.third_person(content, gender)
            clips = {pkg.properties(i)[0]['SequenceName']: i for i, e in pkg.exports.items()
                     if e.kind == 'AnimSequence'}
            for key in sidearms.FAMILIES:
                if not key.startswith(gender[0].lower()):
                    continue
                rig = sidearms.body_model(archive, content, key, gender, pkg)
                filename = sidearms.family_path(key, 'soldier')
                for weapon, category, rigid, count in (
                    ('M4A1', 'AR', rifle, 5),
                    ('USP45', 'PT', pistol, 11),
                    ('Magnum', 'PT', magnum, 11),
                ):
                    export(pkg, rig, rigid, category, assets / 'firing' / weapon / filename,
                           count, clips, write_socket=weapon != 'Magnum')
                print(key, 'standing and crouching fire', flush=True)


if __name__ == '__main__':
    build(models.ROOT / 'work/second' / models.ASSETS, models.SOURCE, Path('build/assets'))
