"""Convert first-person rifle rigs, including weighted magazine seams."""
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


M16_CLIPS = [('idle', 'FP_Idle_M16', 45, 49, 1),
             ('fire', 'FP_Fire_M16', 44, 58, 1),
             ('reload', 'FP_Reload2_M16', 48, 59, 1),
             ('reload1', 'FP_Reload1_M16', 37, 54, 1),
             ('select', 'FP_Select_M16', 47, 56, 1),
             ('postfire', 'FP_PostFire_M16', 46, 55, 1)]

CM901_CLIPS = [('idle', 'FP_Idle_CM901', 97, 126, 1),
               ('fire', 'FP_Fire_CM901', 98, 121, 1),
               ('reload', 'FP_Reload2_CM901', 94, 130, 1),
               ('reload1', 'FP_Reload1_CM901', 93, 129, 1),
               ('select', 'FP_Select_CM901', 90, 118, 1),
               ('postfire', 'FP_PostFire_CM901', 92, 128, 1)]


MP5_CLIPS = [('idle', 'FP_Idle_MP5', 78, 102, 1),
             ('fire', 'FP_Fire_MP5', 82, 99, 1),
             ('reload', 'FP_Reload2_MP5', 73, 107, 1),
             ('reload1', 'FP_Reload1_MP5', 74, 106, 1),
             ('select', 'FP_Select_MP5', 72, 108, 1),
             ('postfire', 'FP_Postfire_MP5', 75, 105, 1)]


# Keep the original AK47 export readable by clients through v0.1.16.
FULL_AK = [(key, seq, gun, arms, 1) for key, seq, gun, arms, _ in CLIPS]
FULL_AK.append(('postfire', 'FP_PostFire_AK', 100, 132, 1))
FULL_M4 = [(*clip, 1) for clip in fp_animation.CLIPS]
FULL_M4.append(('postfire', 'FP_PostFire_M4A1', 98, 129, 1))


def build(archive, out, rifle='AK47', *, full=False, override=None):
    clips, expected = {
        'AK47': (FULL_AK if full else CLIPS, {1, 3, 4, 7}),
        'M4A1': (FULL_M4, {1, 3, 5, 7}),
        'M16': (M16_CLIPS, {1, 2, 4}),
        'CM901': (CM901_CLIPS, {1, 3, 5, 7}),
        'MP5': (MP5_CLIPS, {1, 3, 5, 7, 9}),
    }[rifle]
    out.mkdir(parents=True, exist_ok=True)
    animation = models.ANIMATION.with_name(f'Anim_PC_FP_{rifle}.upk')
    if rifle == 'MP5':
        animation = animation.parent.parent / 'Anim_PC_FP_SMG' / animation.name
    pkg = models.Package(animation)
    batches, joints = [], []
    for part in ('Upper', 'Barrel', 'Lower' if rifle == 'MP5' else 'Stock', 'Magazine'):
        path = models.RIFLE.replace('M4A1', rifle).format(part)
        if rifle == 'MP5':
            path = path.replace('AR_MP5', 'SMG_MP5')
        texture = path.replace('_L0.psk', '_D.tga')
        if rifle == 'CM901' and part in ('Upper', 'Barrel'):
            # PartType_Sight overrides on exports 45 and 29 fold both irons.
            path = path.replace('_L0.psk', '_L0_Flip.psk')
        if rifle == 'M16' and part == 'Stock':
            path = path.replace('M16_Stock_000', 'M16_stock_000')
        table = models.chunks(archive.read(path))
        skeleton = models.skeleton(table)
        if not batches:
            bones = skeleton
        elif not np.array_equal(skeleton['f0'], bones['f0']):
            raise ValueError('Different rifle skeletons')
        weights = models.records(table, 'RAWWEIGHTS', '<f4,<u4,<u4')
        selection = {}
        slots = None if rifle == 'M4A1' else [texture]
        batches.append(list(models.mesh(archive, path, selection=selection, slot_textures=slots)))
        points = np.zeros((len(weights), len(bones)))
        np.add.at(points, (weights['f1'], weights['f2']), weights['f0'])
        joints.append(points[sidearms.vertex_order(selection)])
    vertices = np.concatenate(joints)
    if rifle == 'MP5':
        # The unanimated front sight is rigidly parented to Bone001.
        if bones['f0'][15] != b'Bone_FrontSight' or bones['f3'][15] != 1 or vertices[:, 10:15].any():
            raise ValueError('Unexpected MP5 attachment rig')
        vertices[:, 1] += vertices[:, 15]
        bones, vertices = bones[:10], vertices[:, :10]
        # Hide the spare magazine in the rigid third-person and preview model.
        (_, mag), = batches[-1]
        spare = joints[-1][:, 7] > 0
        if not spare.any() or np.any(spare.reshape(-1, 3) != spare[::3, None]):
            raise ValueError('Expected independent MP5 magazine geometry')
        models.write(archive, out / 'held.bin', batches[:-1] + [[(batches[-1][0][0], mag[~spare])]])
    if set(np.flatnonzero(vertices.any(axis=0))) != expected or not np.allclose(vertices.sum(axis=1), 1):
        raise ValueError('Unexpected rifle skin weights')
    # Shared magazine vertices follow both bones. Store one matrix for each
    # distinct blend, keeping a single byte per vertex in the renderer.
    vertices /= vertices.sum(axis=1, keepdims=True)
    ids = vertices.argmax(axis=1).astype('u1')
    mixed = vertices.max(axis=1) < 1
    blends, lookup = np.unique(vertices[mixed], axis=0, return_inverse=True)
    # Export only the eight animated bones. The remaining leaves
    # (including Bone_FrontSight) have no skin weights or animation tracks.
    if rifle in ('M4A1', 'CM901'):
        bones = bones[:8]
        blends = blends[:, :8]
    if len(bones) + len(blends) > 256:
        raise ValueError('Too many rifle joint blends')
    ids[mixed] = len(bones) + lookup
    if not full:
        models.write(archive, out / 'weapon.bin', batches)
    ids.tofile(out / 'joints.bin')
    animate(archive, out, bones, pkg, override or clips, expected, blends=blends.tolist())


def animate(archive, out, bones, pkg, clips, weighted, combined=False, blends=(), helper=1):
    """Bake the weapon and sleeve transforms in the moving weapon root frame."""
    bind_r, bind_t = models.bind_pose(bones)
    hands = models.skeleton(models.chunks(archive.read(models.ARMS.format('Blue'))))
    hand_frames = []
    motion = StringIO()
    matrices = []
    mirror = sidearms.MIRROR
    if combined:
        # Shared World_Dummy followed by the hand hierarchy and the weapon.
        rig = np.concatenate((hands, bones[1:]))
        parents = rig['f3'][len(hands):]
        parents[parents != 0] += len(hands) - 1
    for action, name, gun, arms, stride in clips:
        duration, rotations, locations, omitted = sidearms.sample_tracks(
            pkg, gun, name, rig if combined else bones, stride, sockets=True)
        if combined:
            if omitted:
                raise ValueError('Incomplete combined rig')
            rotations = np.concatenate((rotations[:, :1], rotations[:, len(hands):]), axis=1)
            locations = np.concatenate((locations[:, :1], locations[:, len(hands):]), axis=1)
        if omitted.intersection(weighted) or pkg.properties(arms)[0]['SequenceName'] != name:
            raise ValueError('Unmatched weapon tracks')
        # Several weapon and hand clips use different sampling rates for
        # the same action, e.g. 136 gun and 141 hand keys on the M249 belt.
        resample = name in ('FP_Reload2_MP5', 'FP_Reload_M249', 'FP_Select_M249', 'FP_Fire_M249')
        length, hr, ht, _ = sidearms.sample_tracks(pkg, arms, name, rig if combined else hands, stride,
                                                  samples=len(rotations) if resample else None)
        hr, ht = hr[:, :len(hands)], ht[:, :len(hands)]
        if (not resample and length != duration) or len(hr) != len(rotations):
            raise ValueError('Hand and weapon timing mismatch')
        for i, time in enumerate(np.linspace(0, duration, len(rotations))):
            r, t = rotations[i], locations[i]
            root = r[helper] @ mirror @ bind_r[helper].T @ mirror
            origin = t[helper] - root @ mirror @ bind_t[helper]
            hand_frames.append(np.concatenate((root.T @ hr[i], ((ht[i] - origin) @ root)[..., None]), axis=2))
            fp_animation.output_row(motion, action, time, origin, root)
            delta = root.T @ r @ mirror @ bind_r.transpose(0, 2, 1) @ mirror
            offset = (t - origin) @ root - (delta @ mirror @ bind_t[..., None])[..., 0]
            pose = np.concatenate((delta, offset[..., None]), axis=2)
            if blends:
                pose = np.concatenate((pose, (np.asarray(blends) @ pose.reshape(len(bones), 12)).reshape(-1, 3, 4)), axis=0)
            if helper != 1:
                pose[[1, helper]] = pose[[helper, 1]]
            matrices.append(pose)
    matrices = np.asarray(matrices, '<f4')
    if not np.isfinite(matrices).all() or not np.allclose(matrices[:, 1], np.eye(3, 4), atol=1e-4):
        raise ValueError('Invalid relative weapon bone transforms')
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
        build(archive, out.parent / "M16", "M16")
        build(archive, out.parent / "CM901", "CM901")
        build(archive, out.parent / "MP5", "MP5")
        for rifle in ('M4A1', 'AK47'):
            build(archive, out.parent / 'rifles' / rifle, rifle, full=True)
