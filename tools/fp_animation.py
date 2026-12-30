"""Read raw UE3 AnimSequence tracks for the supplied M4A1 and character skeletons."""

from struct import unpack_from
import numpy as np

if __package__:
    from .level import Package
else:
    from level import Package

# Export numbers are local to Anim_PC_FP_M4A1.upk in revision 100701.
CLIPS = [('idle', 'FP_Idle_M4A1', 95, 125),
         ('fire', 'FP_Fire_M4A1', 92, 117),
         ('reload', 'FP_Reload2_M4A1', 100, 118),
         ('reload1', 'FP_Reload1_M4A1', 99, 130),
         ('select', 'FP_Select_M4A1', 101, 119)]


def raw_tracks(pkg, index, sequence, bones):
    entry = pkg.exports[index]
    props, pos = pkg.properties(index)
    end = entry.offset + entry.size
    if entry.kind != 'AnimSequence' or props['SequenceName'] != sequence:
        raise ValueError(f'Expected {sequence} in export {index}')
    n, = unpack_from('<I', pkg.data, pos)
    pos += 4
    tags = pkg.properties(entry.outer)[0]['TrackBoneNames']
    names = [pkg.names[k].replace(' ', '-') for k in np.frombuffer(tags, '<u4', offset=4)[::2]]
    # The third-person animation set has the same bones as both character
    # meshes, in a different order. Match tracks to bones before composing.
    lookup = {name.decode(): i for i, name in enumerate(bones['f0'][:n])}
    if len(names) != n or len(lookup) != n or set(lookup) != set(names):
        raise ValueError(f'Unmatched bone names in {sequence}')
    frames = props['NumFrames']
    if not 1 <= frames <= 256:
        raise ValueError(f'Unexpected frame count in {sequence}')
    keys = np.empty((frames, n, 7))
    for name in names:
        bone = lookup[name]
        for offset, components in [(0, 3), (3, 4)]:
            size, count = unpack_from('<II', pkg.data, pos)
            pos += 8
            if size != 4*components or count not in (1, frames) or pos + size*count > end:
                raise ValueError(f'Unsupported raw track in {sequence}')
            values = np.frombuffer(pkg.data, '<f4', count*components, pos)
            keys[:, bone, offset:offset+components] = values.reshape(count, components)
            pos += size*count
    # UE3 archive root rotations use the opposite convention to child keys.
    # Identity roots are common here, but the death animation rotates the root.
    if np.max(np.abs(keys[:, 0, 3:6])) > 1e-12:
        keys[:, 0, 3:6] *= -1
    rotations, locations = world(bones['f3'][:n], keys[:, :, :3], keys[:, :, 3:])
    return props['SequenceLength'], rotations, locations


def world(parents, translations, quaternions):
    """Evaluate local inverse quaternions and translations over all frames."""
    pos = translations.copy()
    q = quaternions / np.linalg.norm(quaternions, axis=-1, keepdims=True)
    x, y, z, w = np.moveaxis(q, -1, 0)
    # A vector is transformed by R @ v, with the inverse of each stored XYZW.
    r = np.stack([1-2*(y*y+z*z), 2*(x*y+z*w), 2*(x*z-y*w),
                  2*(x*y-z*w), 1-2*(x*x+z*z), 2*(y*z+x*w),
                  2*(x*z+y*w), 2*(y*z-x*w), 1-2*(x*x+y*y)], axis=-1)
    r = r.reshape(*q.shape[:-1], 3, 3)
    for i, parent in enumerate(parents):
        if i:
            if parent >= i:
                raise ValueError('Bones must follow their parents')
            pos[:, i] = pos[:, parent] + (r[:, parent] @ pos[:, i, :, None])[..., 0]
            r[:, i] = r[:, parent] @ r[:, i]
    return r, pos


def output_row(stream, action, time, t, r):
    angles = np.degrees([np.arcsin(np.clip(r[2, 0], -1., 1.)),
                         np.arctan2(r[1, 0], r[0, 0]), np.arctan2(r[2, 1], r[2, 2])])
    print(action, *(f'{n:.7f}' for n in (time, *t, *angles)), file=stream)


def motion(path, gun, arms, bind_positions, bind_rotations, weapon_file, magazine_file):
    """Yield the delta transforms taking mirrored PSK arms into rifle space."""
    pkg = Package(path)
    mirror = np.diag([1., -1., 1.])
    _, gun_bind = world(gun['f3'], gun['f5'][None].astype(float), gun['f4'][None].astype(float))
    gun_bind = gun_bind[0] @ mirror
    for action, sequence, gun_idx, arm_idx in CLIPS:
        duration, rg, tg = raw_tracks(pkg, gun_idx, sequence, gun)
        arm_duration, ra, ta = raw_tracks(pkg, arm_idx, sequence, arms)
        if arm_duration != duration or len(ta) != len(tg):
            raise ValueError(f'Different arms and rifle timings in {sequence}')
        for frame, time in enumerate(np.linspace(0, duration, len(ta))):
            # Bone001 has a small non-zero translation in the reference PSK.
            r = rg[frame, 1]
            t = tg[frame, 1] - r @ gun_bind[1]
            output_row(weapon_file, action, time, t, r)

            # The magazine mesh is authored in the same space as the upper.
            mag_r = r.T @ rg[frame, 5]
            mag_t = r.T @ (tg[frame, 5] - t) - mag_r @ gun_bind[5]
            output_row(magazine_file, action, time, mag_t, mag_r)

            # Convert bind coordinates from +Y left to UE's +Y right.
            delta = r.T @ ra[frame] @ mirror @ bind_rotations.transpose(0, 2, 1)
            shift = (ta[frame] - t) @ r - (delta @ bind_positions[..., None])[..., 0]
            yield delta, shift
