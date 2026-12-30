#!/usr/bin/env python3
"""Export SA2's Lobby and inventory motion over the existing gameplay meshes."""

import argparse
from pathlib import Path
from struct import Struct, unpack_from
from tempfile import TemporaryDirectory

import numpy as np

if __package__:
    from . import characters, models, sidearms
else:
    import characters
    import models
    import sidearms


HEADER = Struct('<4sIII')
CLIP = Struct('<16sIf')
VERTEX = np.dtype([('xyz', '<f4', 3), ('bones', 'u1', 4), ('weights', '<f4', 4)])
SEQUENCES = {
    # Export in Anim_Facial_TP_Male, export in Anim_Facial_TP_Female, SequenceName.
    'intro': (103, 114, 'Lobby_IntroAnim_A'),
    'rifle': (83, 91, 'Lobby_AR_M4A1_Idle'),
    'pistol': (91, 99, 'Lobby_PT_Deagle_Idle'),
    'knife': (80, 87, 'Lobby_KN_Idle'),
    'rifleSelect': (84, 92, 'Lobby_AR_M4A1_Select'),
    'pistolSelect': (92, 100, 'Lobby_PT_Deagle_Select'),
    'knifeSelect': (78, 88, 'Lobby_KN_Select'),
}
KNEEL_START = 185
KNEEL_ANCHOR = 200


def read_sequence(pkg, bones, index, name):
    """Match every raw UE3 track to a named bone in the supplied Lobby PSK."""
    entry = pkg.exports[index]
    props, pos = pkg.properties(index)
    if entry.kind != 'AnimSequence' or props['SequenceName'] != name:
        raise ValueError(f'Expected {name} at export {index}')
    frames = props['NumFrames']
    end = entry.offset + entry.size
    tags = pkg.properties(entry.outer)[0]['TrackBoneNames']
    names = [pkg.names[k].replace(' ', '-').encode() for k in np.frombuffer(tags, '<u4', offset=4)[::2]]
    count, = unpack_from('<I', pkg.data, pos)
    pos += 4
    lookup = {bone: i for i, bone in enumerate(bones['f0'])}
    if not (1 < frames <= 2048 and count == len(names) == len(bones) == len(lookup)
            and set(names) == lookup.keys()):
        raise ValueError(f'Incompatible animation rig or length in {name}')
    keys = np.empty((frames, count, 7))
    for bone in names:
        for start, size in ((0, 3), (3, 4)):
            width, n = unpack_from('<II', pkg.data, pos)
            pos += 8
            if width != 4 * size or n not in (1, frames) or pos + width*n > end:
                raise ValueError(f'Unsupported key encoding in {name}')
            values = np.frombuffer(pkg.data, '<f4', n*size, pos).reshape(n, size)
            keys[:, lookup[bone], start:start+size] = values
            pos += width*n
    keys[:, 0, 3:6] *= -1
    rot, loc = models.world(bones['f3'], keys[:, :, :3], keys[:, :, 3:])
    return props['SequenceLength'], rot, loc


def kneeling(bones, seconds, rot, loc):
    """Keep the cinematic's final firing pose in a stationary preview coordinate system."""
    names = list(bones['f0'])
    if len(rot) != 241 or seconds != 8:
        raise ValueError('Unknown Lobby intro timing')
    direction = rot[KNEEL_ANCHOR, names.index(b'W_Helper'), :2, 0]
    x, y = direction / np.linalg.norm(direction)
    align = np.array([[x, y, 0], [-y, x, 0], [0, 0, 1.]])
    anchor = loc[KNEEL_ANCHOR, names.index(b'Bip001-Pelvis001')].copy()
    # The ground of the final firing position is about 150 units below the start.
    anchor[2] = -150.
    return ((len(rot)-1-KNEEL_START) * seconds / (len(rot)-1),
            align @ rot[KNEEL_START:], (loc[KNEEL_START:] - anchor) @ align.T)


def lobby_sequences(archive, parent, gender):
    path = models.SOLDIER.format('Blue').replace('Male', gender) + '_Lobby.psk'
    bones = models.skeleton(models.chunks(archive.read(path)))
    pkg = models.Package(parent / 'Anim_Lobby' / f'Anim_Facial_TP_{gender}.upk')
    clips = {}
    for key, (male, female, name) in SEQUENCES.items():
        index = male if gender == 'Male' else female
        seconds, rot, loc = read_sequence(pkg, bones, index, name)
        if key == 'knife':
            # No distinct unarmed clip is referenced. Reuse its quiet arms-down loop.
            start = 870 if gender == 'Male' else 0
            length = seconds * (len(rot)-1-start) / (len(rot)-1)
            clips['idle'] = length, rot[start:], loc[start:]
        if key == 'intro':
            clips['kneel'] = kneeling(bones, seconds, rot, loc)
        if len(rot) > 256:
            # Keep both endpoints and original duration of the long idle gestures.
            indices = np.rint(np.linspace(0, len(rot)-1, (len(rot)+1)//3+1)).astype(int)
            rot, loc = rot[indices], loc[indices]
        clips[key] = seconds, rot, loc
    return list(bones['f0']), clips


def vertices(bones, parts, order):
    """Store four normalized influences in the soldier.bin triangle and material order."""
    _, _, inverse, origin = next(iter(parts.values()))
    records = {}
    for path, (table, points, part_inverse, part_origin) in parts.items():
        if not np.array_equal(inverse, part_inverse) or not np.array_equal(origin, part_origin):
            # Some accessories have a tiny offset in their reference pose.
            correction = inverse.transpose(0, 2, 1) @ part_inverse
            offset = origin - (correction @ part_origin[..., None])[..., 0]
            points = models.skin(table, points, correction, offset)
        weights = models.records(table, 'RAWWEIGHTS', '<f4,<u4,<u4')
        dense = np.zeros((len(points), len(bones)))
        np.add.at(dense, (weights['f1'], weights['f2']), weights['f0'])
        total = dense.sum(axis=1, keepdims=True)
        if (len(bones) > 256 or (dense < 0).any() or (total <= 0).any()
                or np.max(np.count_nonzero(dense, axis=1)) > 4):
            raise ValueError(f'Unsupported influences for {path}')
        indices = np.argsort(-dense, axis=1, kind='stable')[:, :4]
        values = np.take_along_axis(dense, indices, axis=1) / total
        rows = np.empty(len(points), VERTEX)
        rows['xyz'] = points
        rows['bones'] = np.where(values > 0, indices, 0)
        rows['weights'] = values
        records[path] = rows
    body = np.concatenate([records[path][ids] for path, ids in order])
    if not np.isfinite(body['xyz']).all() or not np.isfinite(body['weights']).all():
        raise ValueError('Invalid skin weights or positions')
    return body, inverse, origin


def write(target, rig, lobby, cinematic_socket):
    bones, helper, socket, parts, order = rig
    names, clips = lobby
    indices = [names.index(n) for n in bones['f0']]
    body, inverse, origin = vertices(bones, parts, order)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.with_suffix('.bones').write_bytes(b'\n'.join([*bones['f0'], b'WeaponPoint', b'']))
    with target.open('wb') as stream:
        stream.write(HEADER.pack(b'PSE1', len(body), len(bones)+1, len(clips)))
        stream.write(body.tobytes())
        for key, (seconds, r, t) in clips.items():
            rot, loc = r[:, indices], t[:, indices]
            rows = np.empty((len(rot), len(bones)+1, 3, 4), '<f4')
            delta = rot @ inverse
            rows[:, :-1, :, :3] = delta
            rows[:, :-1, :, 3] = loc - (delta @ origin[..., None])[..., 0]
            attachment = cinematic_socket if key in ('intro', 'kneel') else socket
            rows[:, -1, :, :3] = rot[:, helper] @ attachment[:, :3]
            rows[:, -1, :, 3] = loc[:, helper] + rot[:, helper] @ attachment[:, 3]
            if not np.isfinite(rows).all():
                raise ValueError(f'Invalid motion for {key}')
            stream.write(CLIP.pack(key.encode('ascii'), len(rows), seconds))
            stream.write(rows.tobytes())


def cinematic_rifle(archive, content, target):
    """Use the exact single-magazine lobby mesh and its four diffuse maps."""
    scene = models.Package(content / 'Umap/Lobby/Final_Lobby_P.umap')
    actor, _ = scene.properties(422)
    component, _ = scene.properties(actor['SkeletalMeshComponent'])
    if (actor['Base'] != 423 or actor['BaseBoneName'] != 'W_Helper'
            or scene.path(component['SkeletalMesh']) != 'Lobby_AnimWeapon_00.Lobby_Anim_AR_AK47_002'):
        raise ValueError('Unexpected lobby weapon attachment')
    pkg = models.Package(content / 'Weapon/Weapon_Original/Lobby_AnimWeapon/Lobby_AnimWeapon_00.upk')
    obj = pkg.exports[5]
    if obj.kind != 'SkeletalMesh' or obj.name != 'Lobby_Anim_AR_AK47_002':
        raise ValueError('Unexpected cinematic weapon')
    _, start = pkg.properties(5)
    data = memoryview(pkg.data)[start:obj.offset+obj.size]
    # Revision 100701, one LOD with four material sections and half precision UVs.
    if (unpack_from('<I', data, 28)[0] != 4 or unpack_from('<III', data, 648) != (4, 1, 4)
            or unpack_from('<II', data, 717) != (2, 32463)
            or unpack_from('<II', data, 826691) != (32, 11705)):
        raise ValueError('Unexpected Lobby AK47 render buffers')
    indices = np.frombuffer(data, '<u2', 32463, 725)
    count = 11705
    v = np.empty((count, 8), '<f4')
    v[:, :3] = np.ndarray((count, 3), '<f4', data, 826699+16, (32, 4))
    normal = np.ndarray((count, 3), 'u1', data, 826699+4, (32, 1))
    v[:, 3:6] = models.unit(normal.astype(float) - 127.5)
    v[:, 6:8] = np.ndarray((count, 2), '<f2', data, 826699+28, (32, 2))
    batches = []
    for i, name in enumerate(('Upper', 'Barrel', 'Stock', 'Magazine')):
        slot, _, first, tris, _ = unpack_from('<HHIIB', data, 660+i*13)
        material, = unpack_from('<i', data, 32+i*4)
        base = f'AR_AK47_{name}'
        if slot != i or pkg.exports[material].name != f'Lobby_Anim_{base}_002_MAT':
            raise ValueError('Unexpected cinematic weapon material')
        tex = f'{base}_002_D'
        if not any(e.name == tex and e.kind == 'Texture2D' for e in pkg.imports.values()):
            raise ValueError(f'Missing lobby texture reference {tex}')
        # UE3's render buffer has opposite winding from models.mesh().
        triangles = indices[first:first+3*tris].reshape(tris, 3)[:, ::-1]
        batches.append((f'- weapons and components/{base}_00/{tex}.tga', v[triangles.ravel()]))
    models.write(archive, target, [batches])
    # The map attaches it to W_Helper directly. Inventory's WeaponPoint has a
    # separate pitch correction of -1200 Unreal rotation units on male bodies.
    return np.asarray(models.matrix(dict(location=actor['RelativeLocation'],
                                         rotation=actor['RelativeRotation'],
                                         scale=(1., 1., 1.), pre_pivot=(0., 0., 0.))))


def build(path, content, out, families=None):
    parent = content / characters.ANIMS
    out.mkdir(parents=True, exist_ok=True)
    with models.source(path) as archive, TemporaryDirectory(dir=out) as tmp:
        attachment = cinematic_rifle(archive, content, Path(tmp) / 'ak47.bin')
        sources = {}
        for key in dict.fromkeys(families or sidearms.FAMILIES):
            gender = 'Male' if key.startswith('m_') else 'Female'
            if gender not in sources:
                pkg = models.Package(parent / ('Anim_PC_TP_' + gender) / f'Anim_PC_Third_{gender}.upk')
                sources[gender] = pkg, lobby_sequences(archive, parent, gender)
            pkg, lobby = sources[gender]
            rig = sidearms.body_model(archive, content, key, gender, pkg)
            target = Path(tmp) / sidearms.family_path(key, 'soldier').with_suffix('.pose')
            write(target, rig, lobby, attachment)
            print(key, len(rig[0]), 'bones,', len(lobby[1]), 'clips,', target.stat().st_size, 'bytes', flush=True)
        for file in Path(tmp).rglob('*'):
            if file.is_file():
                target = out / file.relative_to(tmp)
                target.parent.mkdir(parents=True, exist_ok=True)
                file.replace(target)


if __name__ == '__main__':
    nested = models.ROOT / 'work/second' / models.ASSETS
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', type=Path, default=nested if nested.is_file()
                        else models.ROOT / 'Sudden Attack 2.zip')
    parser.add_argument('--content', type=Path, default=models.SOURCE, help='Path to SA-RE')
    parser.add_argument('--out', type=Path, default=models.ROOT / 'build/assets/preview')
    parser.add_argument('--family', choices=sidearms.FAMILIES, action='append')
    args = parser.parse_args()
    build(args.archive, args.content, args.out, args.family)
