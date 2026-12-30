#!/usr/bin/env python3
"""Export original SA2 pistol and Gurkha meshes with first- and third-person motion."""

import argparse
from io import StringIO
from pathlib import Path
from struct import unpack_from
from tempfile import TemporaryDirectory

import numpy as np

if __package__:
    from . import characters, fp_animation, models
else:
    import characters
    import fp_animation
    import models


FAMILIES = ('m_blue01', 'm_red01', *characters.PLAYERS)
MIRROR = np.diag([1., -1., 1.])
# Action, source sequence, weapon export, hands export, sample stride.
CLIPS = {
    'Anaconda': [
        ('idle', 'FP_Idle_Anaconda', 32, 44, 10),
        ('fire', 'FP_Prefire_Anaconda', 43, 52, 1),
        ('fire', 'FP_Postfire_Anaconda', 42, 50, 1),
        ('reload', 'FP_Reload1_Anaconda', 33, 53, 1),
        ('select', 'FP_Select_Anaconda', 35, 54, 1),
    ],
    'Deagle': [
        ('idle', 'FP_Idle_Deagle', 82, 107, 10),
        ('fire', 'FP_Prefire_Deagle', 78, 108, 1),
        ('fire', 'FP_Postfire_Deagle', 85, 111, 1),
        ('reload', 'FP_Reload2_Deagle', 88, 105, 1),
        ('reload1', 'FP_Reload1_Deagle', 87, 116, 1),
        ('select', 'FP_Select_Deagle', 77, 106, 1),
    ],
    'M93R': [
        ('idle', 'FP_Idle_M93R', 45, 59, 10),
        ('fire', 'FP_Prefire_M93R', 57, 72, 1),
        ('fire', 'FP_Postfire_M93R', 56, 71, 1),
        ('reload', 'FP_Reload2_M93R', 52, 70, 1),
        ('reload1', 'FP_Reload1_M93R', 53, 69, 1),
        ('select', 'FP_Select_M93R', 46, 66, 1),
    ],
    'Magnum': [
        ('idle', 'FP_Idle_Magnum', 27, 38, 10),
        ('fire', 'FP_PreFire_Magnum', 36, 46, 1),
        ('fire', 'FP_PostFire_Magnum', 35, 45, 1),
        ('reload', 'FP_Reload1_Magnum', 37, 47, 1),
        ('select', 'FP_Select_Magnum', 29, 48, 1),
    ],
    'USP45': [
        ('idle', 'FP_Idle_USP45', 41, 54, 10),
        ('fire', 'FP_Prefire_USP45', 44, 58, 1),
        ('fire', 'FP_Postfire_USP45', 37, 57, 1),
        ('reload', 'FP_Reload2_USP45', 46, 60, 2),
        ('reload1', 'FP_Reload1_USP45', 45, 59, 2),
        ('select', 'FP_Select_USP45', 47, 61, 1),
    ],
    'Gurkha': [
        ('idle', 'FP_Idle_Gurkha', 30, 51, 12),
        ('fire', 'FP_Fire_Gurkha', 29, 52, 1),
        ('fire2', 'FP_Fire2_Gurkha', 34, 53, 1),
        ('select', 'FP_Select_Gurkha', 35, 54, 1),
    ],
}
# W_Ready, M_Walk_F, W_Sit_Ready, M_Sit_F in the original character packages.
BODY_CLIPS = {
    'USP45': ('PT', {'Male': (2409, 2446, 2410, 2438), 'Female': (2098, 2144, 2099, 2136)}),
    'Gurkha': ('KN', {'Male': (2314, 2337, 2315, 2328), 'Female': (2006, 2033, 2005, 2025)}),
}


for pistol in ("Magnum", "Anaconda", "Deagle", "M93R"):
    BODY_CLIPS[pistol] = BODY_CLIPS["USP45"]


def sample_tracks(pkg, index, sequence, bones, stride, *, sockets=False, samples=None):
    """Read long raw sequences and map tracks to each PSK's own bone order.

    The knife omits the 13 unweighted terminal bones of the hand skeleton.
    Their bind transforms are retained and the caller checks skin coverage.
    """
    entry = pkg.exports[index]
    props, pos = pkg.properties(index)
    if entry.kind != 'AnimSequence' or props['SequenceName'] != sequence:
        raise ValueError(f'Expected {sequence} at export {index}')
    end = entry.offset + entry.size
    track_count, = unpack_from('<I', pkg.data, pos)
    pos += 4
    tags = pkg.properties(entry.outer)[0]['TrackBoneNames']
    lookup = {name: i for i, name in enumerate(bones['f0'])}
    names = []
    for k, number in np.frombuffer(tags, '<u4', offset=4).reshape(-1, 2):
        name = pkg.names[k].replace(' ', '-')
        # UE3 stores the displayed numeric FName suffix plus one.
        if number and f'{name}_{number - 1}'.encode() in lookup:
            name = f'{name}_{number - 1}'
        names.append(name.encode())
    if (len(names) != track_count or len(set(names)) != track_count or
            not set(names) <= lookup.keys() or len(lookup) != len(bones)):
        raise ValueError(f'Incompatible rig for {sequence}')
    omitted = set(lookup) - set(names)
    if any(not (name.endswith(b'Nub') or (sockets and name.lower().endswith(b'_socket')))
           for name in omitted):
        raise ValueError(f'Missing animation tracks in {sequence}')
    frames = props['NumFrames']
    if not 1 < frames <= 1024 or (frames - 1) % stride:
        raise ValueError(f'Invalid frame count or sample stride in {sequence}')
    n = (frames - 1) // stride + 1
    positions = np.broadcast_to(bones['f5'], (n, len(bones), 3)).astype(float)
    rotations = np.broadcast_to(bones['f4'], (n, len(bones), 4)).astype(float)
    for name in names:
        for dst in (positions, rotations):
            width, count = unpack_from('<II', pkg.data, pos)
            pos += 8
            if width != dst.shape[2]*4 or count not in (1, frames) or pos + count*width > end:
                raise ValueError(f'Unsupported track encoding in {sequence}')
            data = np.frombuffer(pkg.data, '<f4', count * dst.shape[2], pos)
            dst[:, lookup[name]] = data.reshape(count, -1)[::stride]
            pos += width*count
    if samples is not None and samples != n:
        # PlayAnimationData stretches each sequence to the same action duration.
        phase = np.linspace(0., n - 1, samples)
        lo, hi = phase.astype(int), np.ceil(phase).astype(int)
        mix = (phase - lo)[:, None, None]
        positions = positions[lo] * (1 - mix) + positions[hi] * mix
        start, end = rotations[lo], rotations[hi]
        flip = (start * end).sum(axis=2, keepdims=True) < 0
        rotations = start * (1 - mix) + np.where(flip, -end, end) * mix
        # world() normalizes the shortest-path quaternion blend.
    rotations[:, 0, :3] *= -1
    r, t = fp_animation.world(bones['f3'], positions, rotations)
    return props['SequenceLength'], r, t, {lookup[name] for name in omitted}


def sequence(pkg, weapon, table, hands=False):
    """Collect all synchronized rows, joining prefire and postfire at their shared pose."""
    bones = models.skeleton(table)
    weighted = set(models.records(table, 'RAWWEIGHTS', '<f4,<u4,<u4')['f2'])
    previous, offset = None, 0.
    for action, name, gun_idx, arm_idx, stride in CLIPS[weapon]:
        duration, rotations, positions, omitted = sample_tracks(
            pkg, arm_idx if hands else gun_idx, name, bones, stride, sockets=True)
        if omitted & weighted:
            raise ValueError(f'Unanimated weighted bone in {name}')
        if action != previous:
            offset = 0.
        for i, time in enumerate(np.linspace(0, duration, len(positions))):
            if i == 0 and action == previous:
                continue
            yield action, time + offset, rotations[i], positions[i]
        previous = action
        offset += duration


def pose(table, points, bind, r, t, weapon_r, weapon_t):
    """Skin PSK vertices in the moving weapon's local coordinates."""
    bind_r, bind_t = bind
    delta = weapon_r.T @ r @ MIRROR @ bind_r.transpose(0, 2, 1)
    offset = (t - weapon_t) @ weapon_r - (delta @ bind_t[..., None])[..., 0]
    result = models.skin(table, points, delta, offset)
    if not np.isfinite(result).all():
        raise ValueError('Non-finite first-person pose')
    return result


def vertex_order(selection):
    return np.concatenate([indices for parts in selection.values() for _, indices in parts])


def grip_joint(bones, name):
    joint = ('Bone_' + name).encode() if name in ('Magnum', 'Anaconda', 'M93R') else b'Bone001'
    return list(bones['f0']).index(joint)


def weapon_model(archive, pkg, category, name, out, *, held_only=False):
    base = f'{category}_{name}'
    path = f'- weapons and components/{base}/{base}_000_L0.psk'
    table = models.chunks(archive.read(path))
    bones = models.skeleton(table)
    helper = grip_joint(bones, name)
    bind = models.bind_pose(bones)
    points = models.records(table, 'PNTS0000', '(3,)<f4').astype(float)
    motion, transform, frames = StringIO(), [], []
    for action, time, r, t in sequence(pkg, name, table):
        # Remove the reference pose, including the small rotation of the pistol's Bone001.
        rotation = r[helper] @ MIRROR @ bind[0][helper].T @ MIRROR
        location = t[helper] - rotation @ MIRROR @ bind[1][helper]
        fp_animation.output_row(motion, action, time, location, rotation)
        transform.append((action, time, rotation, location))
        if len(transform) == 1 or category == 'Pistol':
            moved = pose(table, points, bind, r, t, rotation, location)
            if len(transform) == 1:
                selection = {}
                mesh = list(models.mesh(archive, path, posed=moved, selection=selection))
                indices = vertex_order(selection)
                rigid = moved[indices]
                if name in ('Magnum', 'Anaconda'):
                    # The FP reload prop parks behind the camera. Collapse only its
                    # triangles in the rigid TP grip, preserving the shared vertex order.
                    weights = models.records(table, 'RAWWEIGHTS', '<f4,<u4,<u4')
                    props = np.isin(bones['f0'][weights['f2']], [b'Bone_Magazine', b'Bone_BulletSet'])
                    hidden = np.isin(indices, weights['f1'][props])
                    if not hidden.any() or np.any(hidden.reshape(-1, 3) != hidden[::3, None]):
                        raise ValueError(f'Expected separate {name} reload geometry')
                    rigid[hidden] = 0
                    # Keep the reload prop only in the first-person animation stream.
                    (_, batch), = mesh
                    batch[:, :3] = rigid
                if held_only:
                    models.write(archive, out / 'held.bin', [mesh])
                    return
                models.write(archive, out / 'weapon.bin', [mesh])
            if category == 'Pistol':
                frames.append(moved[indices].astype('<f4'))
    if frames:
        np.stack(frames).tofile(out / 'weapon.frames')
    (out / 'motion.txt').write_bytes(motion.getvalue().encode('ascii'))
    print(name, len(transform), 'samples,', len(indices), 'weapon vertices', flush=True)
    return transform, rigid


def hand_model(archive, key, rifle, animation):
    gender = 'Male' if key.startswith('m_') else 'Female'
    stem = 'PC_FP_' + gender + '_' + key[2:].capitalize()
    path = f'- PC and NPC/First person (arms)/{stem}/{stem}.psk'
    table = models.chunks(archive.read(path))
    bones = models.skeleton(table)
    points = models.records(table, 'PNTS0000', '(3,)<f4').astype(float)
    bind = models.bind_pose(bones)
    # Use precisely the same reference pose and triangle filtering as models.first_person.
    # Some arm meshes have degenerate faces. Filtering in a different pose shifts the UVs.
    delta, shift = next(models.motion(animation, rifle, bones, bind[1], bind[0], StringIO(), StringIO()))
    reference = models.skin(table, points, delta, shift)
    selection = {}
    slots = (0, 1) if key == 'm_red03' else None
    list(models.mesh(archive, path, posed=reference, selection=selection, slot_textures=slots))
    return table, points, bind, vertex_order(selection)


def hands(pkg, weapon, transforms, rig, target):
    table, points, bind, indices = rig
    target.parent.mkdir(parents=True, exist_ok=True)
    rows = sequence(pkg, weapon, table, hands=True)
    with target.open('wb') as stream:
        for (action, time, r, t), (clip, seconds, wr, wt) in zip(rows, transforms, strict=True):
            if (action, time) != (clip, seconds):
                raise ValueError(f'Hands and {weapon} timings differ for {action}')
            positions = pose(table, points, bind, r, t, wr, wt)
            stream.write(positions[indices].astype('<f4').tobytes())


def family_path(key, model):
    if key == 'm_blue01':
        return Path(model + '.frames')
    if key == 'm_red01':
        return Path(f'red-{model}.frames')
    return Path('characters') / key / (model + '.frames')


def skin_body(component, rotations, locations):
    table, points, inverse, origin = component
    delta = rotations @ inverse
    shift = locations - (delta @ origin[..., None])[..., 0]
    return models.skin(table, points, delta, shift)


def body_model(archive, content, key, gender, pkg):
    """Recover the original soldier.bin triangle order before substituting a weapon."""
    stem = 'PC_TP_' + gender + '_' + key[2:].capitalize()
    base = f'- PC and NPC/Trd person (player characters)/{stem}/{stem}'
    paths = [base + '.psk', base + '_Hair.psk']
    if base + '_Bag.psk' in archive.NameToInfo:
        paths.append(base + '_Bag.psk')
    name, socket = characters.weapon_socket(content, gender, stem)
    parts, selection = {}, {}
    for path in paths:
        table = models.chunks(archive.read(path))
        bind = models.skeleton(table)
        if not parts:
            bones = bind
            helper = list(bones['f0']).index(name)
            _, r, t = models.raw_tracks(pkg, characters.CLIPS[gender][0], 'W_Ready_AR', bones)
        elif not np.array_equal(bones['f0'], bind['f0']):
            raise ValueError(f'Incompatible attachment for {path}')
        bind_r, bind_t = models.bind_pose(bind)
        points = models.records(table, 'PNTS0000', '(3,)<f4').astype(float)
        parts[path] = table, points, MIRROR @ bind_r.transpose(0, 2, 1), bind_t
        reference = skin_body(parts[path], r[0], t[0])
        list(models.mesh(archive, path, posed=reference, selection=selection))
    order = [item for group in selection.values() for item in group]
    return bones, helper, socket, parts, order


def bodies(pkg, gender, weapon, rigid, rig, target):
    """Write 1 standing, 20 walking, 1 crouching and 30 crouch-walking poses."""
    bones, helper, socket, parts, order = rig
    category, exports = BODY_CLIPS[weapon]
    sequences = (f'W_Ready_{category}', f'M_{category}_Walk_F',
                 f'W_Sit_Ready_{category}', f'M_{category}_Sit_F')
    with target.open('wb') as stream:
        for idx, seq, n in zip(exports[gender], sequences, (1, 20, 1, 30), strict=True):
            _, rotations, locations = models.raw_tracks(pkg, idx, seq, bones)
            if len(rotations) != (2 if n == 1 else n):
                raise ValueError(f'Unexpected frame count for {seq}')
            for r, t in zip(rotations[:n], locations[:n], strict=True):
                posed = {name: skin_body(part, r, t) for name, part in parts.items()}
                weapon_r = r[helper] @ socket[:, :3]
                weapon_t = t[helper] + r[helper] @ socket[:, 3]
                vertices = [posed[path][ids] for path, ids in order]
                vertices.append(rigid @ weapon_r.T + weapon_t)
                frame = np.concatenate(vertices).astype('<f4')
                if not np.isfinite(frame).all():
                    raise ValueError(f'Non-finite pose in {seq}')
                stream.write(frame.tobytes())


def build(path, content, out, weapons=None, families=None):
    animation = content / models.ANIMATION.relative_to(models.SOURCE)
    out.mkdir(parents=True, exist_ok=True)
    with models.source(path) as archive, TemporaryDirectory(dir=out) as tmp:
        rifle = models.skeleton(models.chunks(archive.read(models.RIFLE.format('Upper'))))
        sources = {}
        for name in dict.fromkeys(weapons or ('Magnum', 'USP45', 'Gurkha')):
            category = 'Pistol' if BODY_CLIPS[name][0] == 'PT' else 'Knife'
            parent = animation.parent.parent / ('Anim_PC_FP_' + category)
            pkg = models.Package(parent / f'Anim_PC_FP_{name}.upk')
            folder = Path(tmp) / name
            folder.mkdir()
            transforms, rigid = weapon_model(archive, pkg, category, name, folder)
            sources[name] = pkg, folder, transforms, rigid
        third_person = {}
        for key in dict.fromkeys(families or FAMILIES):
            gender = 'Male' if key.startswith('m_') else 'Female'
            if gender not in third_person:
                parent = content / characters.ANIMS / ('Anim_PC_TP_' + gender)
                third_person[gender] = models.Package(parent / f'Anim_PC_Third_{gender}.upk')
            body_pkg = third_person[gender]
            body = body_model(archive, content, key, gender, body_pkg)
            rig = hand_model(archive, key, rifle, animation)
            for name, (pkg, folder, transforms, rigid) in sources.items():
                hands(pkg, name, transforms, rig, folder / family_path(key, 'arms'))
                bodies(body_pkg, gender, name, rigid, body, folder / family_path(key, 'soldier'))
            print(key, len(rig[-1]), 'hand vertices', flush=True)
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
    parser.add_argument('--out', type=Path, default=models.ROOT / 'build/assets')
    parser.add_argument('--weapon', choices=CLIPS, action='append')
    parser.add_argument('--family', choices=FAMILIES, action='append')
    args = parser.parse_args()
    build(args.archive, args.content, args.out, args.weapon, args.family)
