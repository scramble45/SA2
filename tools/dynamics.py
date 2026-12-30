#!/usr/bin/env python3
"""Match the lobby character physics assets to actual weighted PSK hair chains."""

import argparse
from pathlib import Path
from struct import unpack_from

import numpy as np

if __package__:
    from . import models, sidearms
else:
    import models
    import sidearms


def references(raw):
    count, *ids = np.frombuffer(raw, '<i4').tolist()
    if len(ids) != count or any(i <= 0 for i in ids):
        raise ValueError('Invalid physics asset references')
    return ids


def capsule_span(pkg, index, raw):
    """Use the full end-to-end span of the single SphylElem as an inertial length."""
    obj = pkg.exports[index]
    start = pkg.data.index(raw, obj.offset, obj.offset + obj.size)
    geom, _ = pkg.tags(start, start + len(raw))
    capsules = geom['SphylElems']
    if unpack_from('<I', capsules)[0] != 1:
        raise ValueError(f'Expected one hair capsule at export {index}')
    pos = pkg.data.index(capsules, start, start + len(raw))
    shape, _ = pkg.tags(pos + 4, pos + len(capsules))
    span = shape['Length'] + 2 * shape['Radius']
    if not 0 < span < 30:
        raise ValueError(f'Invalid hair capsule at export {index}')
    return span


def constraints(content, gender):
    """Resolve the actual lobby family reference, excluding the legacy Bone-Ponytail rig."""
    family = models.Package(next(content.rglob(f'SA2FamilyInfo_{gender}_Lobby.upk')))
    name = family.path(family.properties(1)[0]['PhysAsset'])
    pkg = models.Package(next(content.rglob(name.split('.')[0] + '.upk')))
    asset = next(i for i, obj in pkg.exports.items()
                 if obj.kind == 'PhysicsAsset' and pkg.path(i) == name)
    props, _ = pkg.properties(asset)
    spans = {}
    for i in references(props['BodySetup']):
        body, _ = pkg.properties(i)
        if body['BoneName'].startswith('BoneHair_'):
            spans[body['BoneName']] = capsule_span(pkg, i, body['AggGeom'])
    joints = {}
    for i in references(props['ConstraintSetup']):
        joint, _ = pkg.properties(i)
        bone = joint['ConstraintBone1']
        if bone not in spans:
            continue
        angles = [joint[a + 'LimitAngle'] for a in ('Swing1', 'Swing2', 'Twist')]
        # Even the last ponytail link stores a nominal angle, though its limit
        # enable flags are absent. Use that conservative bound for the extra turn.
        if len(set(angles)) != 1 or not 0 < angles[0] <= 90:
            raise ValueError(f'Expected equal hair joint limits at export {i}')
        joints[bone] = joint['ConstraintBone2'], spans[bone], np.deg2rad(angles[0])
    if joints.keys() != spans.keys():
        raise ValueError(f'Unmatched hair bodies in {name}')
    return joints


def chain_records(hair, bones, joints):
    """Collect constrained, weighted branches including any unjointed terminal bone."""
    rig = models.skeleton(hair)
    if not all(np.array_equal(rig[k], bones[k]) for k in ('f0', 'f3')):
        raise ValueError('Hair and body skeletons differ')
    weights = models.records(hair, 'RAWWEIGHTS', '<f4,<u4,<u4')
    weighted = set(weights['f2'][weights['f0'] > 0])
    names = [name.decode() for name in bones['f0']]
    children = [[] for _ in bones]
    for i, parent in enumerate(bones['f3'][1:], 1):
        children[parent].append(i)
    bind = models.bind_pose(bones)[1]
    for i, name in enumerate(names):
        if name not in joints or i not in weighted:
            continue
        parent, span, angle = joints[name]
        # The skeleton has extra non-physical controls between Head and the first joint.
        ancestor = int(bones['f3'][i])
        while ancestor and names[ancestor] != parent:
            ancestor = int(bones['f3'][ancestor])
        if names[ancestor] != parent:
            raise ValueError(f'Invalid attachment for {name}')
        end = i
        while children[end]:
            if children[end] != [end + 1] or not names[end + 1].startswith('BoneHair_'):
                raise ValueError(f'Expected an unbranched hair chain at {name}')
            end += 1
        # The end of the last link has no separate PSK bone. Continue its incoming axis.
        direction = bind[i + 1] - bind[i] if end > i else bind[i] - bind[ancestor]
        direction /= np.linalg.norm(direction)
        if not np.isfinite(direction).all():
            raise ValueError(f'Invalid hair link at {name}')
        yield i, end, *bind[i], *direction, span, angle


def build(path, content, out, families=None):
    with models.source(path) as archive:
        for gender in ('Male', 'Female'):
            keys = [k for k in sidearms.FAMILIES if k.startswith(gender[0].lower())
                    and (not families or k in families)]
            if not keys:
                continue
            joints = constraints(content, gender)
            for key in keys:
                stem = f'PC_TP_{gender}_{key[2:].capitalize()}'
                base = f'- PC and NPC/Trd person (player characters)/{stem}/{stem}'
                bones = models.skeleton(models.chunks(archive.read(base + '.psk')))
                hair = models.chunks(archive.read(base + '_Hair.psk'))
                rows = list(chain_records(hair, bones, joints))
                filename = sidearms.family_path(key, 'soldier').with_suffix('.dyn')
                target = out / 'preview' / filename
                target.parent.mkdir(parents=True, exist_ok=True)
                text = f'DYN1 {len(bones)} {len(rows)}\n'
                for first, last, *values in rows:
                    text += f'{first} {last} ' + ' '.join(f'{v:.9g}' for v in values) + '\n'
                target.write_bytes(text.encode('ascii'))
                print(filename, len(rows), 'constrained joints')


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
