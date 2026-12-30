"""Build the optional M4A1 sight from the supplied revision 100701 packages."""
from pathlib import Path
from struct import pack, unpack_from
from PIL import Image

import numpy as np

if __package__:
    from . import loadout_audio, models, secondary, sfx, warehouse
else:
    import loadout_audio, models, secondary, sfx, warehouse


def lod(lib, mesh, index_offset, vertex_offset, indices, count):
    pkg, i = lib.lookup(mesh)
    obj = pkg.exports[i]
    data = memoryview(pkg.data)[pkg.properties(i)[1]:obj.offset + obj.size]
    if (obj.kind != 'SkeletalMesh' or unpack_from('<II', data, index_offset) != (2, indices)
            or unpack_from('<II', data, vertex_offset) != (36, count)):
        raise ValueError('Unexpected render buffers for ' + mesh)
    start = vertex_offset + 8
    v = np.empty((count, 8), '<f4')
    v[:, :3] = np.ndarray((count, 3), '<f4', data, start + 16, (36, 4))
    v[:, 3:6] = models.unit(np.ndarray((count, 3), 'u1', data, start + 4, (36, 1)).astype(float) - 127.5)
    v[:, 6:8] = np.ndarray((count, 2), '<f2', data, start + 28, (36, 2))
    bones = np.ndarray(count, 'u1', data, start + 8, (36,))
    idx = np.frombuffer(data, '<u2', indices, index_offset + 8).reshape(-1, 3)[:, ::-1]
    # Both attachment chains have identity rotations in their reference pose.
    base = 56 + 4 * unpack_from('<I', data, 28)[0]
    offsets, sockets = [], {}
    for n in range(unpack_from('<I', data, base)[0]):
        name, *values = unpack_from('<i8x7f4xi', data, base + 4 + 52 * n)
        point = np.array(values[4:7]) + (offsets[values[-1]] if n else 0)
        offsets.append(point)
        if pkg.names[name] in ('World_Dummy', 'Bone001', 'Dummy001', 'DotSight_socket'):
            if not np.allclose(values[:3], 0, atol=.0001):
                raise ValueError('Rotated socket chain')
            sockets[pkg.names[name]] = point
    return v, idx, bones, sockets


def build(content, root):
    lib = warehouse.Library(content)
    info = secondary.m4_parts(content)
    rifle = models.Package(content / secondary.ARCH / 'Weapons/SA2Weapon_M4A1.upk')
    sight, = loadout_audio.tagged(rifle, 91, 'Meshes', array=True)
    rail, faces, joints, mounts = lod(lib, info['rail'], 874, 428267, 19797, 5964)
    dot, tris, _, points = lod(lib, rifle.path(sight['Mesh1P']), 232, 267647, 12036, 3741)
    socket, = [s for s in info['optic_sockets'] if s['mesh'] == 'DotSight_000_L0']
    mount = mounts['DotSight_socket']
    dot[:, :3] += mount
    eye = mount + points[socket['BoneName']] + socket['RelativeLocation']
    if not np.all(joints[faces] == joints[faces[:, :1]]):
        raise ValueError('Mixed rail bone weights')
    # The front sight retracts after 150 ms. The bolt follows rig joint 3.
    batches = [(f'rail{i}', rail[faces[joints[faces[:, 0]] == i].ravel()]) for i in range(3)]
    # Sections 0 and 1 are transparent exterior/interior glass.
    batches.append(('housing', dot[tris[162:].ravel()]))
    batches.append(('glass', dot[tris[:162].ravel()]))
    images = {f'rail{i}': lib.pixels('AR_M4A1_Upper_00.AR_M4A1_Upper_000_D', 1024 if not i else 512)
              for i in range(3)}
    images['housing'] = lib.pixels('DotSight_00.DotSight_000_D', 1024)
    images['glass'] = Image.new('RGB', (4, 4), (133, 181, 195))
    out = root / 'rifles/M4A1'
    out.mkdir(parents=True, exist_ok=True)
    models.write(None, out / 'sight.bin', [batches], images)
    (out / 'sight.txt').write_text(' '.join(map(str, -eye)) + '\n')
    # The supplied DXT5 normals carry X in alpha and Y in green. Keep
    # specular intensity and gloss in the other two channels.
    with (out / 'metal.bin').open('wb') as dest:
        for base in ('AR_M4A1_Upper_00.AR_M4A1_Upper_000', 'DotSight_00.DotSight_000'):
            normal = lib.pixels(base + '_N', 2048)
            spec = lib.pixels(base + '_S', 2048)
            if normal.size != spec.size or normal.mode != 'RGBA':
                raise ValueError('Unexpected sight surface maps')
            packed = Image.merge('RGBA', (normal.getchannel('A'), normal.getchannel('G'),
                                          spec.getchannel('A'), spec.convert('L')))
            dest.write(pack('<II', *packed.size))
            dest.write(packed.tobytes())
    print('Sight offset', -eye)
    bank = models.Package(next(content.rglob('SA2_Weapon_AR_PrecisionSight.upk')))
    lines = []
    audio = root / 'audio'
    audio.mkdir(exist_ok=True)
    for i, key in [(1, 'ads-in'), (2, 'ads-out')]:
        wave, = loadout_audio.cue_waves(bank, bank.path(i))
        sfx.save(audio / (key + '.wav'), sfx.sound(bank, wave))
        lines.append(f'{key} {bank.stem} {wave}')
    (audio / 'precision.txt').write_text('\n'.join(lines) + '\n')


if __name__ == '__main__':
    build(models.SOURCE, Path('build/assets'))
