#!/usr/bin/env python3
"""Build local, textured model batches and animation data from supplied SA2 assets."""

import argparse
from contextlib import contextmanager
from io import BytesIO, StringIO
from pathlib import Path, PurePosixPath
from shutil import copyfileobj
from struct import Struct
from tempfile import TemporaryFile
from zipfile import ZipFile

import numpy as np
from PIL import Image

if __package__:
    from .fp_animation import motion, raw_tracks, world
    from .level import Package, matrix
else:
    from fp_animation import motion, raw_tracks, world
    from level import Package, matrix

ROOT = Path(__file__).resolve().parents[1]
ASSETS = 'SuddenAttack2Assets.zip'
SOURCE = ROOT / 'work/SuddenAttack2/SA2Game/Content/SA-RE'
ANIMATION = (SOURCE / 'Animation/Anim_Original'
             / 'Anim_PC_First_Person/Anim_PC_FP_Assult/Anim_PC_FP_M4A1.upk')
RIFLE = '- weapons and components/AR_M4A1_{0}_00/AR_M4A1_{0}_000_L0.psk'
ARMS = '- PC and NPC/First person (arms)/PC_FP_Male_{0}01/PC_FP_Male_{0}01.psk'
SOLDIER = '- PC and NPC/Trd person (player characters)/PC_TP_Male_{0}01/PC_TP_Male_{0}01'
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


def skeleton(table):
    return records(table, 'REFSKELT', 'S64,<u4,<u4,<u4,(4,)<f4,(3,)<f4,V16')


def bind_pose(bones):
    rotations, positions = world(bones['f3'], bones['f5'][None].astype(float),
                                 bones['f4'][None].astype(float))
    return rotations[0], positions[0]


def weapon_socket(content, team):
    """Read the attachment point directly from the corresponding character UPK."""
    path = content / 'Character/CH_Original/PC_Original/PC_Third_Person/PC_TP_Male'
    return read_socket(path / f'PC_TP_Male_{team}01.upk')


def read_socket(path):
    package = Package(path)
    for i, entry in package.exports.items():
        if entry.kind == 'SkeletalMeshSocket':
            tags, _ = package.properties(i)
            if tags['SocketName'] == 'WeaponPoint':
                transform = matrix(dict(location=tags.get('RelativeLocation', (0., 0., 0.)),
                                        rotation=tags.get('RelativeRotation', (0, 0, 0)),
                                        scale=tags.get('RelativeScale', (1., 1., 1.)),
                                        pre_pivot=(0., 0., 0.)))
                return tags['BoneName'].encode(), np.asarray(transform)
    raise ValueError(f'Missing WeaponPoint socket in {path}')


def third_person(archive, team, content, package, pieces, prefix, out):
    """Skin the authored rifle and movement tracks and attach the weapon."""
    paths = [SOLDIER.format(team) + suffix + '.psk' for suffix in ('', '_Hair', '_Bag')]
    emit_body(archive, paths, weapon_socket(content, team), package, pieces, prefix, out)


def emit_body(archive, paths, attachment, package, pieces, prefix, out,
              clips=(2036, 2057, 2037, 2002, 2194)):
    """Sample one character's own rig, attachments, weapon socket and sequence exports."""
    ready, walk, sit, crouch, fall = clips
    bones = skeleton(chunks(archive.read(paths[0])))
    name, socket = attachment
    helper = list(bones['f0']).index(name)
    components = []
    for path in paths:
        table = chunks(archive.read(path))
        bind = skeleton(table)
        if not np.array_equal(bind['f0'], bones['f0']):
            raise ValueError(f'Incompatible attachment for {path}')
        bind_r, bind_t = bind_pose(bind)
        points = records(table, 'PNTS0000', '(3,)<f4').astype(float)
        inv = np.diag([1., -1., 1.]) @ bind_r.transpose(0, 2, 1)
        components.append((path, table, points, inv, bind_t))

    # The indices captured while writing the standing pose also select each
    # animated point. They include UV seams and repeated texture groups.
    selection = {}

    def pose(r, t):
        placed = {}
        for path, table, points, inverse, bind_t in components:
            delta = r @ inverse
            shift = t - (delta @ bind_t[..., None])[..., 0]
            placed[path] = skin(table, points, delta, shift)
        weapon_r = r[helper] @ socket[:, :3]
        weapon_t = t[helper] + r[helper] @ socket[:, 3]
        for path in pieces:
            placed[path] = rifle[path] @ weapon_r.T + weapon_t
        return placed

    rifle = {}
    for path in pieces:
        pts = records(chunks(archive.read(path)), 'PNTS0000', '(3,)<f4')
        rifle[path] = pts * [1., -1., 1.]
    _, ready_r, ready_t = raw_tracks(package, ready, 'W_Ready_AR', bones)
    standing = pose(ready_r[0], ready_t[0])
    meshes = [mesh(archive, path, posed=xyz, selection=selection)
              for path, xyz in standing.items()]
    write(archive, out / f'{prefix}soldier.bin', meshes)
    order = [item for parts in selection.values() for item in parts]

    for suffix, sequences in [
        ('', [(walk, 'M_AR_Walk_F', range(20))]),
        ('-crouch', [(sit, 'W_Sit_Ready_AR', range(1)), (crouch, 'M_AR_Sit_F', range(30))]),
        ('-death', [(fall, 'D_Head_B', range(0, 46, 5))]),
    ]:
        filename = out / f'{prefix}soldier{suffix}.frames'
        with filename.open('wb') as file:
            for export, name, samples in sequences:
                _, rotations, locations = raw_tracks(package, export, name, bones)
                if samples[-1] >= len(rotations):
                    raise ValueError(f'Missing animation frames in {name}')
                for index in samples:
                    placed = pose(rotations[index], locations[index])
                    frame = np.concatenate([placed[path][ids] for path, ids in order])
                    if not np.isfinite(frame).all():
                        raise ValueError(f'Invalid motion data in {name}')
                    file.write(frame.astype('<f4').tobytes())
                print(' ', filename.name, name, len(samples), 'samples')


def skin(table, points, delta, shift):
    weights = records(table, 'RAWWEIGHTS', '<f4,<u4,<u4')
    w, idx, joint = weights['f0'], weights['f1'], weights['f2']
    moved = np.einsum('ijk,ik->ij', delta[joint], points[idx]) + shift[joint]
    result = np.zeros_like(points)
    np.add.at(result, idx, moved * w[:, None])
    return result / np.bincount(idx, weights=w, minlength=len(points))[:, None]


def mesh(archive, path, posed=None, selection=None, slot_textures=None):
    table = chunks(archive.read(path))
    points = records(table, 'PNTS0000', '(3,)<f4').astype(float)
    wedges = records(table, 'VTXW0000', '<u4,(2,)<f4,V4')
    faces = records(table, 'FACE0000', '(3,)<u2,u1,u1,<u4')
    materials = records(table, 'MATT0000', 'S64,V24')['f0']
    if posed is not None:
        points = posed  # Already in UE axes after retargeting.
    else:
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
        if slot_textures is not None:
            path_tga = slot_textures[i]
        else:
            filename = name.decode() + '.mat'
            mat = str(PurePosixPath(path).parent / filename)
            if mat not in archive.NameToInfo:
                # Some Blue meshes reference a single shared material in the Red folder.
                mat, = [n for n in archive.namelist() if n.endswith('/' + filename)]
            lines = archive.read(mat).decode().splitlines()
            fields = dict(s.split('=', 1) for s in lines if '=' in s)
            # Eyelashes need an opacity channel and the lens has no diffuse map.
            if 'Diffuse' not in fields or b'Eyelashes' in name:
                continue
            tex = fields['Diffuse'] + '.tga'
            path_tga = SHARED + tex if tex == 'Eye_D.tga' else str(PurePosixPath(mat).parent / tex)
        mask = (faces['f1'] == i) & (np.linalg.norm(face_normals, axis=1) > 1e-8)
        if selection is not None:
            selection.setdefault(path_tga, []).append((path, idx[mask].ravel()))
        yield path_tga, vertices[mask].reshape(-1, 8)


def write(archive, target, meshes, images=None):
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
            with (images[name] if images is not None else Image.open(BytesIO(archive.read(name)))) as image:
                out.write(BATCH.pack(len(values), image.width, image.height))
                out.write(image.convert('RGB').tobytes())
            out.write(values.tobytes())
            bounds.extend((values[:, :3].min(axis=0), values[:, :3].max(axis=0)))
            count += len(values)
    print(target.name, count // 3, 'triangles, bounds',
          np.min(bounds, axis=0).round(2), np.max(bounds, axis=0).round(2))


def first_person(archive, animation, team, prefix, out, *, path=None, images=None):
    path = path or ARMS.format(team)
    table = chunks(archive.read(path))
    arms = skeleton(table)
    gun = skeleton(chunks(archive.read(RIFLE.format('Upper'))))
    frames, positions = bind_pose(arms)
    points = records(table, 'PNTS0000', '(3,)<f4').astype(float)
    gun_file, mag_file = StringIO(), StringIO()
    with (out / f'{prefix}arms.frames').open('wb') as file:
        poses = motion(animation, gun, arms, positions, frames, gun_file, mag_file)
        for index, (delta, shift) in enumerate(poses):
            moved = skin(table, points, delta, shift)
            if not np.isfinite(moved).all():
                raise ValueError(f'Invalid motion data at frame {index}')
            if index == 0:
                selection = {}
                slots = list(images) if images is not None else None
                batches = mesh(archive, path, posed=moved, selection=selection, slot_textures=slots)
                write(archive, out / f'{prefix}arms.bin', [batches], images)
                vertex_ids = np.concatenate([ids for parts in selection.values() for _, ids in parts])
                if path == ARMS.format(team) and len(vertex_ids) != {'Blue': 22212, 'Red': 20694}[team]:
                    raise ValueError('Unexpected first-person topology')
            file.write(moved[vertex_ids].astype('<f4').tobytes())
    return gun_file.getvalue(), mag_file.getvalue()


def build(path, out, animation=ANIMATION, content=SOURCE):
    out.mkdir(parents=True, exist_ok=True)
    with source(path) as archive:
        pieces = [RIFLE.format(p) for p in ('Upper', 'Barrel', 'Stock', 'Magazine')]
        write(archive, out / 'rifle.bin', [mesh(archive, p) for p in pieces])
        package = Package(content / 'Animation/Anim_Original/Anim_PC_Third_Person'
                          / 'Anim_PC_TP_Male/Anim_PC_Third_Male.upk')
        tracks = None
        for team, prefix in [('Blue', ''), ('Red', 'red-')]:
            gun, mag = first_person(archive, animation, team, prefix, out)
            if tracks is None:
                tracks = gun, mag
                (out / 'motion.txt').write_text(gun, encoding='ascii')
                (out / 'magazine.txt').write_text(mag, encoding='ascii')
            elif tracks != (gun, mag):
                raise ValueError('The first-person weapon tracks must agree across teams')
            third_person(archive, team, content, package, pieces, prefix, out)


if __name__ == '__main__':
    default = ROOT / 'work' / 'second' / ASSETS
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--archive', type=Path, default=default if default.exists()
                    else ROOT / 'Sudden Attack 2.zip')
    ap.add_argument('--out', type=Path, default=ROOT / 'build' / 'assets')
    ap.add_argument('--content', type=Path, default=SOURCE, help='Path to SA-RE')
    ap.add_argument('--animation', type=Path, help='Optional M4A1 animation package override')
    args = ap.parse_args()
    animation = args.animation or args.content / ANIMATION.relative_to(SOURCE)
    build(args.archive, args.out, animation, args.content)
