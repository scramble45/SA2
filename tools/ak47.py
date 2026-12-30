"""Convert the base multiplayer AK47, including both animated magazine bones."""
from io import StringIO
import numpy as np

if __package__:
    from . import models, sidearms, fp_animation
else:
    import models, sidearms, fp_animation

CLIPS = [('idle', 'FP_Idle_AK', 91, 129, 10),
         ('fire', 'FP_Fire_AK', 96, 125, 1),
         ('reload', 'FP_Reload2_AK', 102, 124, 2),
         ('reload1', 'FP_Reload1_AK', 103, 133, 2),
         ('select', 'FP_Select_AK', 101, 134, 1)]


def build(archive, out):
    out.mkdir(parents=True, exist_ok=True)
    pkg = models.Package(models.ANIMATION.with_name('Anim_PC_FP_AK47.upk'))
    batches, joints = [], []
    for part in ('Upper', 'Barrel', 'Stock', 'Magazine'):
        path = models.RIFLE.replace('M4A1', 'AK47').format(part)
        table = models.chunks(archive.read(path))
        skeleton = models.skeleton(table)
        if not batches:
            bones = skeleton
        elif not np.array_equal(skeleton['f0'], bones['f0']):
            raise ValueError('Different AK47 skeletons')
        weights = models.records(table, 'RAWWEIGHTS', '<f4,<u4,<u4')
        if not np.allclose(weights['f0'], 1):
            raise ValueError('Expected rigid AK47 parts')
        selection = {}
        texture = path.replace('_L0.psk', '_D.tga')
        batches.append(list(models.mesh(archive, path, selection=selection, slot_textures=[texture])))
        joint = np.full(len(weights), 255, dtype='u1')
        joint[weights['f1']] = weights['f2']
        joints.append(joint[sidearms.vertex_order(selection)])
    joints = np.concatenate(joints)
    if set(joints) != {1, 3, 4, 7}:
        raise ValueError('Unexpected AK47 weighted joints')
    models.write(archive, out / 'weapon.bin', batches)
    joints.tofile(out / 'joints.bin')
    bind_r, bind_t = models.bind_pose(bones)
    hands = models.skeleton(models.chunks(archive.read(models.ARMS.format('Blue'))))
    hand_frames = []
    motion = StringIO()
    matrices = []
    mirror = sidearms.MIRROR
    for action, name, gun, arms, stride in CLIPS:
        duration, rotations, locations, omitted = sidearms.sample_tracks(
            pkg, gun, name, bones, stride, sockets=True)
        if omitted.intersection(joints) or pkg.properties(arms)[0]['SequenceName'] != name:
            raise ValueError('Unmatched AK47 tracks')
        length, hr, ht, _ = sidearms.sample_tracks(pkg, arms, name, hands, stride)
        if length != duration or len(hr) != len(rotations):
            raise ValueError('AK47 hand and weapon timing mismatch')
        for i, time in enumerate(np.linspace(0, duration, len(rotations))):
            r, t = rotations[i], locations[i]
            root = r[1] @ mirror @ bind_r[1].T @ mirror
            origin = t[1] - root @ mirror @ bind_t[1]
            hand_frames.append(np.concatenate((root.T @ hr[i], ((ht[i] - origin) @ root)[..., None]), axis=2))
            fp_animation.output_row(motion, action, time, origin, root)
            delta = root.T @ r @ mirror @ bind_r.transpose(0, 2, 1) @ mirror
            offset = (t - origin) @ root - (delta @ mirror @ bind_t[..., None])[..., 0]
            matrices.append(np.concatenate((delta, offset[..., None]), axis=2))
    matrices = np.asarray(matrices, '<f4')
    if not np.isfinite(matrices).all() or not np.allclose(matrices[:, 1], np.eye(3, 4), atol=1e-4):
        raise ValueError('Invalid relative AK47 bone transforms')
    hand_frames = np.asarray(hand_frames, '<f4')
    if not np.isfinite(hand_frames).all():
        raise ValueError('Invalid hand poses')
    hand_frames.tofile(out / 'hands.frames')
    (out / 'hands.txt').write_text(''.join(name.decode() + '\n' for name in hands['f0']), encoding='ascii')
    matrices.tofile(out / 'joints.frames')
    (out / 'motion.txt').write_text(motion.getvalue(), encoding='ascii')


def hand_rigs(archive, out):
    """Store each sleeve once, with influences in animation bone space."""
    upper = models.skeleton(models.chunks(archive.read(models.RIFLE.format('Upper'))))
    order = (out / 'hands.txt').read_text().splitlines()
    for family in sidearms.FAMILIES:
        table, points, (rotation, origin), indices = sidearms.hand_model(
            archive, family, upper, models.ANIMATION)
        names = models.skeleton(table)['f0']
        weights = models.records(table, 'RAWWEIGHTS', '<f4,<u4,<u4')
        ids, bones = weights['f1'], weights['f2']
        local = np.einsum('nji,nj->ni', rotation[bones], points[ids] - origin[bones]) @ sidearms.MIRROR
        total = np.bincount(ids, weights=weights['f0'])
        data = np.empty(len(ids), dtype='<u4,<u4,<f4,(3,)<f4')
        data['f0'] = ids
        data['f1'] = [order.index(names[b].decode()) for b in bones]
        data['f2'] = weights['f0'] / total[ids]
        data['f3'] = local
        if not np.isfinite(local).all() or not np.all(total[indices] > 0):
            raise ValueError(f'Invalid sleeve binding for {family}')
        with (out / (family + '.rig')).open('wb') as stream:
            np.array([len(points), len(data), len(indices)], '<u4').tofile(stream)
            data.tofile(stream)
            indices.astype('<u4').tofile(stream)


def source():
    nested = models.ROOT / 'work/second' / models.ASSETS
    return models.source(nested if nested.is_file() else models.ROOT / 'Sudden Attack 2.zip')


if __name__ == '__main__':
    with source() as archive:
        out = models.ROOT / 'build/assets/AK47'
        build(archive, out)
        hand_rigs(archive, out)
