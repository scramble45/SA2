#!/usr/bin/env python3
"""Build private rigid-body profiles from the character's PhysicsAsset and weighted PSKs."""
import argparse
from pathlib import Path
from struct import pack, unpack_from
from tempfile import TemporaryDirectory

import numpy as np

if __package__:
    from . import characters, dynamics, locomotion, models, preview_poses, ragdoll, sidearms
else:
    import characters, dynamics, locomotion, models, preview_poses, ragdoll, sidearms


def asset(content, gender):
    name = 'PC_TP_' + gender
    pkg = models.Package(content / characters.PC / 'PC_Third_Person' / name / (name + '_PhysicsAsset.upk'))
    props, _ = pkg.properties(next(i for i, obj in pkg.exports.items() if obj.kind == 'PhysicsAsset'))
    bodies = {pkg.properties(i)[0]['BoneName']: i for i in dynamics.references(props['BodySetup'])}
    constraints = [pkg.properties(i)[0] for i in dynamics.references(props['ConstraintSetup'])]
    # The collision-disable table follows the tagged properties of the instance.
    instance = props['DefaultInstance']
    _, offset = pkg.properties(instance)
    obj = pkg.exports[instance]
    count, = unpack_from('<I', pkg.data, offset)
    if offset + 4 + count * 12 != obj.offset + obj.size:
        raise ValueError('Unexpected collision pair layout')
    names = list(bodies)
    disabled = {frozenset((names[a], names[b])) for a, b, _ in
                np.frombuffer(pkg.data, '<u4', count*3, offset+4).reshape(-1, 3)}
    joints = {x['ConstraintBone1']: x for x in constraints}
    if disabled != {frozenset((k, j['ConstraintBone2'])) for k, j in joints.items()}:
        raise ValueError('This rig disables collisions outside its joint pairs')
    return pkg, bodies, joints


def rigid(rotation, pos):
    if not np.allclose(rotation.T @ rotation, np.eye(3), atol=.0002) or np.linalg.det(rotation) < .999:
        raise ValueError('Invalid rigid frame')
    return np.column_stack((rotation, pos)).astype('<f4').tobytes()


def moments(kind, size):
    """Volume and diagonal inertia per unit mass, in each primitive's local frame."""
    if kind == 0:
        return np.prod(size), (size @ size - size**2) / 12
    r, length = size[:2]
    caps = (4 / 3) * np.pi * r**3
    barrel = np.pi * r**2 * length
    total = caps + barrel
    radial = (barrel * (r*r/4 + length**2/12) +
              caps * (.4*r*r + length**2/4 + 3*length*r/8)) / total
    axial = (barrel/2 + .4*caps) * r*r / total
    return total, np.array([radial, radial, axial])


def body_data(pkg, index):
    props, _ = pkg.properties(index)
    obj = pkg.exports[index]
    start = pkg.data.index(props['AggGeom'], obj.offset, obj.offset + obj.size)
    geom, _ = pkg.tags(start, start + len(props['AggGeom']))
    shapes = []
    for key, raw in geom.items():
        kind = ('BoxElems', 'SphereElems', 'SphylElems').index(key)
        for part, _, _ in locomotion.nested_array(pkg, index, raw):
            tm = np.array(part['TM']).reshape(4, 4)
            rotation, pos = tm[:3, 1:].T, tm[3, 1:]
            dims = np.array([part[x] for x in 'XYZ'] if kind == 0 else
                            [part['Radius'], part.get('Length', 0.), 0.])
            volume, inertia = moments(kind, dims)
            shapes.append((volume, pos, rotation @ np.diag(inertia) @ rotation.T,
                           pack('<I3f', kind, *dims) + rigid(rotation, pos)))
    volume = sum(v for v, *_ in shapes)
    center = sum(v * p for v, p, *_ in shapes) / volume
    tensor = np.zeros((3, 3))
    for v, p, inertia, _ in shapes:
        d = p - center
        tensor += v * (inertia + np.eye(3) * (d @ d) - np.outer(d, d)) / volume
    values, axes = np.linalg.eigh(tensor)
    if np.linalg.det(axes) < 0:
        axes[:, 2] *= -1
    if not np.all(values > 0):
        raise ValueError('Non-positive principal inertia')
    mass = volume**.75 * np.clip(props.get('MassScale', 1.), .01, 100.)
    return (pack('<I4f', len(shapes), mass, *values) + rigid(axes, center)
            + b''.join(s[-1] for s in shapes))


def constraint(joint):
    def frame(n):
        x = np.array(joint.get('PriAxis'+n, (1, 0, 0)))
        y = np.array(joint.get('SecAxis'+n, (0, 1, 0)))
        # Joint translations are serialized in meters, mesh shapes in centimeters.
        return rigid(np.column_stack((x, y, np.cross(x, y))),
                     100 * np.array(joint.get('Pos'+n, (0, 0, 0))))
    angles = [joint.get(k+'LimitAngle', 0) if joint.get('b'+k.rstrip('12')+'Limited') else 180
              for k in ('Swing1', 'Swing2', 'Twist')]
    return frame('1') + frame('2') + pack('<3f', *np.deg2rad(angles))


def profile(archive, content, gender, key, anim, setup, material):
    pkg, bodies, joints = setup
    bones, _, _, parts, order = sidearms.body_model(archive, content, key, gender, anim)
    vertices, inverse, origin = preview_poses.vertices(bones, parts, order)
    names = [v.decode() for v in bones['f0']]
    weights = set(vertices['bones'][vertices['weights'] > 0])
    # Retain the physical ancestors of weighted hair, excluding other styles.
    active = set()
    for index in weights:
        while index:
            active.add(names[index])
            index = bones['f3'][index]
    selected = [name for name in names if name in bodies and
                (name.startswith('Bip001-') or name in active)]
    if len([x for x in selected if x.startswith('Bip001-')]) != 20:
        raise ValueError('Incomplete character skeleton')
    owners = np.zeros(len(names), dtype='u1')
    for i, name in enumerate(names):
        owners[i] = selected.index(name) if name in selected else owners[bones['f3'][i]]
    data = bytearray(pack('<4s3I4f', b'PHS1', len(selected), len(names), len(vertices), *material))
    data += owners.tobytes() + bytes(names.index(n) for n in ragdoll.joint_names(gender))
    for i, name in enumerate(selected):
        bone = names.index(name)
        parent = selected.index(joints[name]['ConstraintBone2']) if i else 0
        if i and parent >= i:
            raise ValueError('Physics hierarchy is not topological')
        # The animation sampler includes the PSK mirroring transform.
        data += pack('<3I', bone, parent, name.startswith('BoneHair_'))
        data += np.column_stack((inverse[bone].T, origin[bone])).astype('<f4').tobytes()
        data += body_data(pkg, bodies[name])
        if i:
            data += constraint(joints[name])
    _, r, t = models.raw_tracks(anim, characters.CLIPS[gender][-1], 'D_Head_B', bones)
    delta = r[::5] @ inverse
    shift = t[::5] - (delta @ origin[..., None])[..., 0]
    if len(delta) != 10:
        raise ValueError('Expected ten handoff frames')
    data += np.concatenate((delta, shift[..., None]), axis=3).astype('<f4').tobytes()
    return data, len(selected)


def build(path, content, out):
    out.mkdir(parents=True, exist_ok=True)
    male = asset(content, 'Male')
    pkg = male[0]
    mat = pkg.properties(next(i for i, obj in pkg.exports.items() if obj.kind == 'PhysicalMaterial'))[0]
    params = [mat[k] for k in ('Friction', 'Restitution', 'LinearDamping', 'AngularDamping')]
    with models.source(path) as archive, TemporaryDirectory(dir=out) as tmp:
        for gender in ('Male', 'Female'):
            setup = male if gender == 'Male' else asset(content, gender)
            folder = content / characters.ANIMS / ('Anim_PC_TP_' + gender)
            anim = models.Package(folder / f'Anim_PC_Third_{gender}.upk')
            for key in sidearms.FAMILIES:
                if key[0] != gender[0].lower():
                    continue
                data, count = profile(archive, content, gender, key, anim, setup, params)
                name = sidearms.family_path(key, 'soldier').with_suffix('.phys')
                dest = Path(tmp) / name
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(data)
                print(key, count, 'bodies', count - 1, 'constraints')
        for file in Path(tmp).rglob('*.phys'):
            dest = out / file.relative_to(tmp)
            dest.parent.mkdir(parents=True, exist_ok=True)
            file.replace(dest)


if __name__ == '__main__':
    nested = models.ROOT / 'work/second' / models.ASSETS
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', type=Path, default=nested if nested.is_file()
                        else models.ROOT / 'Sudden Attack 2.zip')
    parser.add_argument('--content', type=Path, default=models.SOURCE)
    parser.add_argument('--out', type=Path, default=models.ROOT / 'build/assets')
    args = parser.parse_args()
    build(args.archive, args.content, args.out)
