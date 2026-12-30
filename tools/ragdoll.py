#!/usr/bin/env python3
"""Build 18-joint corpse rigs from SA2 body meshes, skin weights and original fall poses."""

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


HEADER = Struct('<4sII')
VERTEX = np.dtype([('rest', '<f4', 3), ('segments', 'u1', 4), ('weights', '<f4', 4)])
PARENT = (-1, 0, 1, 2, 2, 4, 5, 2, 7, 8, 0, 10, 11, 12, 0, 14, 15, 16)


def joint_names(gender):
    head_suffix = '1' if gender == 'Male' else '001'
    names = ['Pelvis001', 'Spine002', 'Neck' + head_suffix, 'Head' + head_suffix]
    for parts in [('UpperArm', 'Forearm', 'Hand'), ('Thigh', 'Calf', 'Foot', 'Toe')]:
        names.extend(f'{side}-{part}001' for side in ('L', 'R') for part in parts)
    return ['Bip001-' + name for name in names]


def head_offset(content, gender):
    """Use the physics shape center, since the head pivot is near the jaw."""
    stem = 'PC_TP_' + gender
    path = content / characters.PC / 'PC_Third_Person' / stem / (stem + '_PhysicsAsset.upk')
    pkg = models.Package(path)
    for i, obj in pkg.exports.items():
        if obj.kind != 'RB_BodySetup':
            continue
        props, _ = pkg.properties(i)
        if props['BoneName'] != joint_names(gender)[3]:
            continue
        raw = props['AggGeom']
        start = pkg.data.index(raw, obj.offset, obj.offset + obj.size)
        end = start + len(raw)
        shapes, _ = pkg.tags(start, end)
        key = 'SphereElems' if gender == 'Male' else 'SphylElems'
        pos = pkg.data.index(shapes[key], start, end)
        if unpack_from('<I', pkg.data, pos)[0] != 1:
            raise ValueError(f'Expected one head shape in {path}')
        entry, _ = pkg.tags(pos + 4, end)
        # This archive serializes each matrix row as WXYZ, including the origin row.
        matrix = np.asarray(entry['TM']).reshape(4, 4)
        if not np.array_equal(matrix[:, 0], [0., 0., 0., 1.]):
            raise ValueError(f'Unexpected physics matrix layout in {path}')
        return matrix[3, 1:]
    raise ValueError(f'Missing head body in {path}')


def inverse_masses(content, gender):
    """Map UE3 body masses onto the reduced joints. Common density and scale cancel."""
    stem = 'PC_TP_' + gender
    pkg = models.Package(content / characters.PC / 'PC_Third_Person' / stem / (stem + '_PhysicsAsset.upk'))
    names = joint_names(gender)
    support = {names[0]: [0], names[1]: [1], names[2]: [2], names[3]: [3],
               'Bip001-Spine001': [0, 1], 'Bip001-Spine003': [1, 2]}
    for side, arm, leg in [('L', 4, 10), ('R', 7, 14)]:
        support[f'Bip001-{side}-Clavicle001'] = [2, arm]
        for joint in (arm, arm + 1, leg, leg + 1, leg + 2):
            support[names[joint]] = [joint, joint + 1]
        support[names[arm + 2]] = [arm + 2]
    masses = np.zeros(len(names))
    for i, obj in pkg.exports.items():
        if obj.kind != 'RB_BodySetup':
            continue
        props, _ = pkg.properties(i)
        anchors = support.pop(props['BoneName'], None)
        if anchors is None:
            continue  # Hair has a separate solver.
        raw = props['AggGeom']
        start = pkg.data.index(raw, obj.offset, obj.offset + obj.size)
        end = start + len(raw)
        shapes, _ = pkg.tags(start, end)
        volume = 0.
        for key in ('BoxElems', 'SphereElems', 'SphylElems'):
            if key not in shapes:
                continue
            pos = pkg.data.index(shapes[key], start, end)
            count, = unpack_from('<I', pkg.data, pos)
            pos += 4
            for _ in range(count):
                shape, pos = pkg.tags(pos, end)
                if key == 'BoxElems':
                    volume += shape['X'] * shape['Y'] * shape['Z']
                else:
                    radius = shape['Radius']
                    volume += np.pi * radius**2 * (shape.get('Length', 0.) + 4 * radius / 3)
        if not np.isfinite(volume) or volume <= 0:
            raise ValueError('Unsupported body shape for ' + props['BoneName'])
        # URB_BodyInstance::UpdateMassProperties scales each body before distribution.
        masses[anchors] += volume**.75 * np.clip(props.get('MassScale', 1.), .01, 100.) / len(anchors)
    if support or np.any(masses <= 0):
        raise ValueError('Incomplete physics bodies for ' + gender)
    return masses[0] / masses


def segment_map(bones, gender):
    """Map weighted bones to the child index of the corresponding physical segment."""
    names = joint_names(gender)
    anchors = {names[0]: 1, names[1]: 2, names[2]: 3, names[3]: 3}
    for side, arm, leg in [('L', 4, 10), ('R', 7, 14)]:
        anchors[f'Bip001-{side}-Clavicle001'] = arm
        anchors[names[arm]] = arm + 1
        anchors[names[arm+1]] = arm + 2
        anchors[names[leg]] = leg + 1
        anchors[names[leg+1]] = leg + 2
        anchors[names[leg+2]] = leg + 3
        for prefix in ('Bone', 'Bip001'):
            anchors[f'{prefix}-{side}-Shoulder001'] = arm
            anchors[f'{prefix}-{side}-Hip001'] = leg
    # Smaller helpers, fingers, toes and hair inherit the nearest mapped ancestor.
    segments = np.zeros(len(bones), dtype='u1')
    for i, (name, parent) in enumerate(zip(bones['f0'], bones['f3'])):
        segments[i] = anchors.get(name.decode(), segments[parent])
    return segments


def reduce_weights(table, count, segments):
    weights = models.records(table, 'RAWWEIGHTS', '<f4,<u4,<u4')
    influence, point, bone = weights['f0'], weights['f1'], weights['f2']
    if (not np.isfinite(influence).all() or np.any(influence < 0) or
            np.any((segments[bone] == 0) & (influence > 0))):
        raise ValueError('Invalid or unmapped skin influence')
    sums = np.zeros((count, len(PARENT)), dtype=float)
    np.add.at(sums, (point, segments[bone]), influence)
    totals = sums.sum(axis=1, keepdims=True)
    if np.any(totals <= 0) or np.any(np.count_nonzero(sums, axis=1) > 4):
        raise ValueError('Expected one to four nonzero segment weights per point')
    order = np.argsort(-sums, axis=1, kind='stable')[:, :4]
    values = np.take_along_axis(sums, order, axis=1) / totals
    order[values == 0] = 0
    return order, values


def convert(archive, content, key, gender, pkg, offset):
    bones, _, _, parts, order = sidearms.body_model(archive, content, key, gender, pkg)
    _, r, t = models.raw_tracks(pkg, characters.CLIPS[gender][-1], 'D_Head_B', bones)
    ids = [list(bones['f0']).index(name.encode()) for name in joint_names(gender)]
    joints = t[::5, ids].copy()
    joints[:, 3] += r[::5, ids[3]] @ offset
    segments = segment_map(bones, gender)
    vertices = {}
    for path, component in parts.items():
        points = sidearms.skin_body(component, r[0], t[0])
        records = np.empty(len(points), dtype=VERTEX)
        records['rest'] = points
        records['segments'], records['weights'] = reduce_weights(component[0], len(points), segments)
        vertices[path] = records
    body = np.concatenate([vertices[path][ids] for path, ids in order])
    if (not np.isfinite(joints).all() or not np.isfinite(body['rest']).all() or
            set(np.unique(body['segments'])) != set(range(len(PARENT)))):
        raise ValueError(f'Incomplete rig for {key}')
    return joints.astype('<f4'), body


def build(path, content, out, families=None):
    out.mkdir(parents=True, exist_ok=True)
    with models.source(path) as archive, TemporaryDirectory(dir=out) as tmp:
        for gender in ('Male', 'Female'):
            keys = [k for k in sidearms.FAMILIES if k.startswith(gender[0].lower())
                    and (not families or k in families)]
            if not keys:
                continue
            folder = content / characters.ANIMS / ('Anim_PC_TP_' + gender)
            pkg = models.Package(folder / f'Anim_PC_Third_{gender}.upk')
            offset = head_offset(content, gender)
            for key in keys:
                joints, body = convert(archive, content, key, gender, pkg, offset)
                filename = sidearms.family_path(key, 'soldier').with_suffix('.rig')
                target = Path(tmp) / filename
                target.parent.mkdir(parents=True, exist_ok=True)
                with target.open('wb') as stream:
                    stream.write(HEADER.pack(b'RIG1', len(PARENT), len(body)))
                    stream.write(joints[0].tobytes())
                    stream.write(body.tobytes())
                    stream.write(joints[1:].tobytes())
                print(filename, len(body), 'vertices')
        for file in Path(tmp).rglob('*.rig'):
            target = out / file.relative_to(tmp)
            target.parent.mkdir(parents=True, exist_ok=True)
            file.replace(target)


if __name__ == '__main__':
    nested = models.ROOT / 'work/second' / models.ASSETS
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', type=Path, default=nested if nested.is_file()
                        else models.ROOT / 'Sudden Attack 2.zip')
    parser.add_argument('--content', type=Path, default=models.SOURCE, help='Path to SA-RE')
    parser.add_argument('--out', type=Path, default=models.ROOT / 'build/assets')
    parser.add_argument('--family', choices=sidearms.FAMILIES, action='append')
    args = parser.parse_args()
    build(args.archive, args.content, args.out, args.family)
