#!/usr/bin/env python3
"""Build local, textured model batches and animation data from supplied SA2 assets."""

import argparse
from contextlib import contextmanager
from io import BytesIO
from pathlib import Path, PurePosixPath
from shutil import copyfileobj
from struct import Struct
from tempfile import TemporaryFile
from zipfile import ZipFile

import numpy as np
from PIL import Image

if __package__:
    from .fp_animation import motion, world
else:
    from fp_animation import motion, world

ROOT = Path(__file__).resolve().parents[1]
ASSETS = 'SuddenAttack2Assets.zip'
ANIMATION = (ROOT / 'work/SuddenAttack2/SA2Game/Content/SA-RE/Animation/Anim_Original'
             / 'Anim_PC_First_Person/Anim_PC_FP_Assult/Anim_PC_FP_M4A1.upk')
RIFLE = '- weapons and components/AR_M4A1_{0}_00/AR_M4A1_{0}_000_L0.psk'
ARMS = '- PC and NPC/First person (arms)/PC_FP_Male_Blue01/PC_FP_Male_Blue01.psk'
SOLDIER = '- PC and NPC/Trd person (player characters)/PC_TP_Male_Blue01/PC_TP_Male_Blue01'
SHARED = '- shared textures - eyeballs etc/Parent_Texture/'
HEADER = Struct('<20s3I')
BATCH = Struct('<III')


@contextmanager
def source(path):
    """Accept the original outer ZIP or the already extracted assets ZIP."""
    with ZipFile(path) as archive:
        member = f'Sudden Attack 2/{ASSETS}'
        if member in archive.namelist():
            with TemporaryFile() as nested:
                with archive.open(member) as raw:
                    copyfileobj(raw, nested, length=1024*1024)
                with ZipFile(nested) as assets:
                    yield assets
        else:
            yield archive


def chunks(data):
    result = {}
    offset = 0
    while offset < len(data):
        tag, _, size, count = HEADER.unpack_from(data, offset)
        tag = tag.rstrip(b'\0').decode('ascii')
        offset += HEADER.size
        end = offset + size * count
        if end > len(data) or tag in result:
            raise ValueError(f'Malformed PSK section {tag}')
        result[tag] = (size, memoryview(data)[offset:end])
        offset = end
    return result


def records(table, key, dtype):
    size, data = table[key]
    if size != np.dtype(dtype).itemsize:
        raise ValueError(f'Unsupported {key} record width {size}')
    return np.frombuffer(data, dtype=dtype)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def cross_matrix(v):
    x, y, z = v
    return np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])


def align(a, b):
    a, b = unit(a), unit(b)
    v = cross_matrix(np.cross(a, b))
    return np.eye(3) + v + (v @ v) / (1. + a @ b)


def rotation(axis, angle):
    a = np.radians(angle)
    v = cross_matrix(unit(axis))
    return np.eye(3) + np.sin(a)*v + (1 - np.cos(a))*(v @ v)


def joint_between(shoulder, wrist, lengths, pole):
    """Solve the middle joint of a two-link limb with a bend direction."""
    u, v = lengths
    d = np.linalg.norm(wrist - shoulder)
    if not abs(u-v) < d < u+v:
        raise ValueError(f'Joint is out of reach ({d:.1f} cm)')
    direction = (wrist - shoulder) / d
    height = (u*u - v*v + d*d) / (2*d)
    side = unit(pole - (pole @ direction)*direction)
    return shoulder + height*direction + np.sqrt(u*u - height*height)*side


def skeleton(table):
    return records(table, 'REFSKELT', 'S64,<u4,<u4,<u4,(4,)<f4,(3,)<f4,V16')


def bind_pose(bones):
    rotations, positions = world(bones['f3'], bones['f5'][None].astype(float),
                                 bones['f4'][None].astype(float))
    return rotations[0], positions[0]


def pose(table, points, origin, step):
    """Place the soldier in a staggered stance and reach for the mounted weapon."""
    bones = skeleton(table)
    names = [n.decode() for n in bones['f0']]
    parents = bones['f3']
    frames, positions = bind_pose(bones)
    # World-space deltas for each joint and its attached vertices.
    delta = np.tile(np.eye(3), (len(bones), 1, 1))
    shift = np.zeros_like(positions)
    pelvis = positions[2]
    hip_shift = np.array([0., 0., -4.])
    torso = rotation([0, 0, 1], -18) @ rotation([0, 1, 0], 5)
    delta[2:60] = torso
    shift[2:60] = pelvis + hip_shift - torso @ pelvis
    neck = positions[58]
    tilt = rotation([0, 1, 0], 9) @ rotation([1, 0, 0], 12)
    delta[58:60] = tilt
    shift[58:60] = torso @ neck + shift[6] - tilt @ neck

    for thigh, foot_offset in [(60, [-14, -6, 0]), (67, [12, 5, 0])]:
        if step:
            # Keep both contact frames at the same waist height for blending.
            forward = (thigh == 67) == (step > 0)
            foot_offset = [21 if forward else -22, foot_offset[1] * .45,
                           0 if forward else 3]
        knee, foot = thigh+3, thigh+4
        hip, old_knee, ankle = positions[[thigh, knee, foot]]
        lengths = np.linalg.norm([old_knee - hip, ankle - old_knee], axis=1)
        new_hip, new_ankle = hip + hip_shift, ankle + foot_offset
        pole = np.array([1., np.sign(hip[1])*.25, 0.])
        new_knee = joint_between(new_hip, new_ankle, lengths, pole)
        upper_leg = align(old_knee - hip, new_knee - new_hip)
        lower_leg = align(ankle - old_knee, new_ankle - new_knee)
        delta[thigh:knee] = upper_leg
        shift[thigh:knee] = new_hip - upper_leg @ hip
        delta[[knee, thigh+6]] = lower_leg
        shift[[knee, thigh+6]] = new_knee - lower_leg @ old_knee
        shift[foot:foot+2] = foot_offset

    for left in (True, False):
        upper, fore, hand, twists = ((8, 12, 16, [13, 15]) if left else
                                     (33, 37, 41, [38, 40]))
        if 'Hand' not in names[hand] or 'Forearm' not in names[fore]:
            raise ValueError('Unexpected skeleton for Blue01')
        shoulder, old_elbow, old_wrist = positions[[upper, fore, hand]]
        target_shoulder = delta[upper] @ shoulder + shift[upper]
        wrist = origin + ([15., 4., 0.9] if left else [-12., -3.3, -4.5])
        lengths = np.linalg.norm([old_elbow - shoulder, old_wrist - old_elbow], axis=1)
        pole = np.array([0., .45 if left else -.9, -1.])
        target_elbow = joint_between(target_shoulder, wrist, lengths, pole)
        arm_rot = align(old_elbow - shoulder, target_elbow - target_shoulder)
        fore_rot = align(old_wrist - old_elbow, wrist - target_elbow)

        # Rotate a palm under the handguard, the other around the pistol grip.
        if left:
            hand_rot = (rotation([0, 0, 1], -23) @ rotation([0, 1, 0], -9)
                        @ rotation([1, 0, 0], -68) @ np.diag([1, -1, -1]))
        else:
            hand_rot = rotation([0, 0, 1], 6) @ rotation([0, 1, 0], -8)
        hand_rot = hand_rot @ frames[hand].T
        # Third-person hands are a little larger than the first-person gloves.
        hand_scale = .83

        for i, name in enumerate(names):
            if i == upper:
                delta[i], shift[i] = arm_rot, target_shoulder - arm_rot @ shoulder
            elif i == fore or i in twists:
                r = fore_rot
                if i in twists:
                    # Twist the sleeve gradually, maintaining the forearm axis.
                    axis = unit(wrist - target_elbow)
                    a, b = fore_rot @ frames[hand, :, 2], hand_rot @ frames[hand, :, 2]
                    a, b = unit(a - axis*(a @ axis)), unit(b - axis*(b @ axis))
                    degrees = np.degrees(np.arctan2(axis @ np.cross(a, b), a @ b))
                    r = rotation(axis, degrees*(.33 if i == twists[0] else .8)) @ r
                delta[i], shift[i] = r, target_elbow - r @ old_elbow
            elif i == hand:
                delta[i] = hand_scale*hand_rot
                shift[i] = wrist - delta[i] @ old_wrist
            elif upper < i < fore or ('Elbow' in name and fore < i < hand):
                delta[i], shift[i] = delta[upper], shift[upper]
            elif 'Finger' in name and ('-L-' in name if left else '-R-' in name):
                p = parents[i]
                delta[i], shift[i] = delta[p], shift[p]
                label = name.split('Finger')[1]
                if label.startswith('0') and len(label) < 3:
                    if left and p == hand:
                        pivot = delta[i] @ positions[i] + shift[i]
                        bend = rotation([0, 1, 0], 23)
                        delta[i] = bend @ delta[i]
                        shift[i] = pivot + bend @ (shift[i] - pivot)
                    continue
                finger = label.lstrip('0')[0]
                stage = 0 if p == hand else (1 if parents[p] == hand else 2)
                if left:
                    angle = (18, 26, 23)[stage]
                elif finger == '1':
                    angle = 18
                else:
                    angle = (54, 24, 38)[stage]
                pivot = delta[i] @ positions[i] + shift[i]
                bend = rotation(hand_rot @ frames[hand, :, 2], angle)
                delta[i] = bend @ delta[i]
                shift[i] = pivot + bend @ (shift[i] - pivot)

    return skin(table, points, delta, shift)


def skin(table, points, delta, shift):
    weights = records(table, 'RAWWEIGHTS', '<f4,<u4,<u4')
    w, idx, joint = weights['f0'], weights['f1'], weights['f2']
    moved = np.einsum('ijk,ik->ij', delta[joint], points[idx]) + shift[joint]
    result = np.zeros_like(points)
    np.add.at(result, idx, moved * w[:, None])
    return result / np.bincount(idx, weights=w, minlength=len(points))[:, None]


def mesh(archive, path, origin=(0., 0., 0.), step=None, arm_points=None):
    table = chunks(archive.read(path))
    points = records(table, 'PNTS0000', '(3,)<f4').astype(float)
    wedges = records(table, 'VTXW0000', '<u4,(2,)<f4,V4')
    faces = records(table, 'FACE0000', '(3,)<u2,u1,u1,<u4')
    materials = records(table, 'MATT0000', 'S64,V24')['f0']
    origin = np.asarray(origin)
    if arm_points is not None:
        points = arm_points  # Already in UE axes after retargeting.
    else:
        points = pose(table, points, origin, step) if step is not None else points + origin
        points[:, 1] *= -1

    idx = wedges['f0'][faces['f0']]
    uv = wedges['f1'][faces['f0']]
    xyz = points[idx]
    a, b, c = xyz.transpose(1, 0, 2)
    face_normals = np.cross(b - a, c - a)
    normals = np.zeros_like(points)
    for corner in idx.T:
        np.add.at(normals, corner, face_normals)
    normals = unit(normals)[idx]
    # Hard edges in these exports already use separate points.
    normals = np.where(np.linalg.norm(normals, axis=2, keepdims=True) < .5,
                       unit(face_normals)[:, None, :], normals)
    vertices = np.concatenate([xyz, normals, uv], axis=2).astype('<f4')
    for i, name in enumerate(materials):
        parent = PurePosixPath(path).parent
        mat = archive.read(str(parent / (name.decode() + '.mat'))).decode()
        fields = dict(s.split('=', 1) for s in mat.splitlines() if '=' in s)
        # Eyelashes need an opacity channel and the lens has no diffuse map.
        if 'Diffuse' not in fields or b'Eyelashes' in name:
            continue
        tex = fields['Diffuse'] + '.tga'
        path_tga = SHARED + tex if tex == 'Eye_D.tga' else str(parent / tex)
        mask = (faces['f1'] == i) & (np.linalg.norm(face_normals, axis=1) > 1e-8)
        yield path_tga, vertices[mask].reshape(-1, 8)


def write(archive, target, meshes):
    grouped = {}
    for batches in meshes:
        for name, rows in batches:
            grouped.setdefault(name, []).append(rows)
    bounds = []
    count = 0
    with target.open('wb') as out:
        for name, parts in grouped.items():
            values = np.concatenate(parts).astype('<f4', copy=False)
            if not len(values) or not np.isfinite(values).all():
                raise ValueError(f'Bad vertices in {name}')
            with Image.open(BytesIO(archive.read(name))) as image:
                out.write(BATCH.pack(len(values), image.width, image.height))
                out.write(image.convert('RGB').tobytes())
            out.write(values.tobytes())
            bounds.extend((values[:, :3].min(axis=0), values[:, :3].max(axis=0)))
            count += len(values)
    print(target.name, count // 3, 'triangles, bounds',
          np.min(bounds, axis=0).round(2), np.max(bounds, axis=0).round(2))


def first_person(archive, animation, out):
    table = chunks(archive.read(ARMS))
    arms = skeleton(table)
    gun = skeleton(chunks(archive.read(RIFLE.format('Upper'))))
    frames, positions = bind_pose(arms)
    points = records(table, 'PNTS0000', '(3,)<f4').astype(float)
    wedges = records(table, 'VTXW0000', '<u4,(2,)<f4,V4')
    faces = records(table, 'FACE0000', '(3,)<u2,u1,u1,<u4')
    order = np.argsort(faces['f1'], kind='stable')
    # Both glove and sleeve batches are fully opaque, with no degenerate faces.
    vertex_ids = wedges['f0'][faces['f0'][order]].ravel()
    if len(vertex_ids) != 22212:
        raise ValueError('Unexpected first-person topology')
    with (
        (out / 'motion.txt').open('w', encoding='ascii') as gun_file,
        (out / 'magazine.txt').open('w', encoding='ascii') as mag_file,
        (out / 'arms.frames').open('wb') as file,
    ):
        poses = motion(animation, gun, arms, positions, frames, gun_file, mag_file)
        for index, (delta, shift) in enumerate(poses):
            moved = skin(table, points, delta, shift)
            if not np.isfinite(moved).all():
                raise ValueError(f'Invalid motion data at frame {index}')
            if index == 0:
                write(archive, out / 'arms.bin', [mesh(archive, ARMS, arm_points=moved)])
            file.write(moved[vertex_ids].astype('<f4').tobytes())


def build(path, out, animation=ANIMATION):
    out.mkdir(parents=True, exist_ok=True)
    with source(path) as archive:
        pieces = [RIFLE.format(p) for p in ('Upper', 'Barrel', 'Stock', 'Magazine')]
        write(archive, out / 'rifle.bin', [mesh(archive, p) for p in pieces])
        first_person(archive, animation, out)
        shoulder_mount = (35., -8., 146.)
        for step, variant in [(0, ''), (1, '-left'), (-1, '-right')]:
            body = [mesh(archive, SOLDIER + s + '.psk', shoulder_mount, step)
                    for s in ('', '_Hair', '_Bag')]
            weapon = [mesh(archive, p, shoulder_mount) for p in pieces]
            write(archive, out / f'soldier{variant}.bin', body + weapon)


if __name__ == '__main__':
    default = ROOT / 'work' / 'second' / ASSETS
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--archive', type=Path, default=default if default.exists()
                    else ROOT / 'Sudden Attack 2.zip')
    ap.add_argument('--out', type=Path, default=ROOT / 'build' / 'assets')
    ap.add_argument('--animation', type=Path, default=ANIMATION)
    args = ap.parse_args()
    build(args.archive, args.out, args.animation)
