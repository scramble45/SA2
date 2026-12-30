"""Mount the M4A1 and CM901 sights from the supplied revision 100701 packages."""
from pathlib import Path
from struct import pack, unpack_from
from PIL import Image

import numpy as np

if __package__:
    from . import level, loadout_audio, models, particles, secondary, sfx, warehouse
else:
    import level, loadout_audio, models, particles, secondary, sfx, warehouse


def mesh_data(lib, mesh):
    pkg, i = lib.lookup(mesh)
    obj = pkg.exports[i]
    if obj.kind != 'SkeletalMesh':
        raise ValueError('Expected a skeletal mesh for ' + mesh)
    data = memoryview(pkg.data)[pkg.properties(i)[1]:obj.offset + obj.size]
    return pkg, data


def lod(lib, mesh, index_offset, vertex_offset, indices, count):
    pkg, data = mesh_data(lib, mesh)
    if (unpack_from('<II', data, index_offset) != (2, indices)
            or unpack_from('<II', data, vertex_offset) != (36, count)):
        raise ValueError('Unexpected render buffers for ' + mesh)
    start = vertex_offset + 8
    v = np.empty((count, 8), '<f4')
    v[:, :3] = np.ndarray((count, 3), '<f4', data, start + 16, (36, 4))
    v[:, 3:6] = models.unit(np.ndarray((count, 3), 'u1', data, start + 4, (36, 1)).astype(float) - 127.5)
    v[:, 6:8] = np.ndarray((count, 2), '<f2', data, start + 28, (36, 2))
    bones = np.ndarray(count, 'u1', data, start + 8, (36,))
    idx = np.frombuffer(data, '<u2', indices, index_offset + 8).reshape(-1, 3)[:, ::-1]
    return v, idx, bones, sockets(pkg, data)


def sockets(pkg, data):
    # Both attachment chains have identity rotations in their reference pose.
    base = 56 + 4 * unpack_from('<I', data, 28)[0]
    offsets, sockets = [], {}
    for n in range(unpack_from('<I', data, base)[0]):
        name, *values = unpack_from('<i8x7f4xi', data, base + 4 + 52 * n)
        point = np.array(values[4:7]) + (offsets[values[-1]] if n else 0)
        offsets.append(point)
        if pkg.names[name] in ('World_Dummy', 'Bone001', 'Dummy001', 'DotSight_socket', 'LaserSight_socket'):
            if not np.allclose(values[:3], 0, atol=.0001):
                raise ValueError('Rotated socket chain')
            sockets[pkg.names[name]] = point
    return sockets


def laser_material(lib, mesh, mount, points):
    """Place the foreground beam on the attachment's particle socket."""
    pkg, index = lib.lookup(mesh)
    socket, = [pkg.properties(i)[0] for i, obj in pkg.exports.items()
               if obj.outer == index and obj.kind == 'SkeletalMeshSocket'
               and pkg.properties(i)[0]['SocketName'] == 'LaserParticle_socket']
    origin = mount + points[socket['BoneName']] + socket['RelativeLocation']
    fx, system = lib.lookup('Weapon_FX_01.Flare.P_WP_LaserSight_01')

    def refs(obj, key):
        return [i for i, in level._array(fx.properties(obj)[0][key], 'i')]

    emitter, = refs(system, 'Emitters')
    lod, = refs(emitter, 'LODLevels')
    props = fx.properties(lod)[0]
    material = fx.properties(props['RequiredModule'])[0]['Material']
    beam = fx.properties(props['TypeDataModule'])[0]
    if (fx.path(material) != 'Env_FX_01.ramp.M_LaserBeam_01' or beam['Sheets'] != 3
            or any(socket.get('RelativeRotation', ()))):
        raise ValueError('Unexpected laser sight effect')
    fields = {k: particles.distribution(fx, i, v)
              for i in refs(lod, 'Modules') for k, v in fx.properties(i)[0].items()
              if k in ('Target', 'StartSize', 'ColorOverLife', 'AlphaOverLife')}
    length, y, z = fields['Target']['Constant']
    color = fields['ColorOverLife']['samples']
    if y or z or not np.allclose(color, color[0]):
        raise ValueError('Unexpected laser direction or color curve')
    width = fields['StartSize']['Constant'][0]
    alpha = fields['AlphaOverLife']['Constant']
    mask = lib.pixels('Env_FX_01.ramp.T_Mask_08_01', 512)
    noise = lib.pixels('Env_FX_01.Env.T_Env_09', 256)
    if mask.size != (512, 128) or noise.size != (256, 256):
        raise ValueError('Unexpected laser mask dimensions')
    return (pack('<4s9f', b'LS01', *origin, length, width, *color[0], alpha)
            + mask.getchannel('R').tobytes() + noise.getchannel('R').tobytes())


def evolution_material(lib, base):
    # CM901_002_Evolution overrides the colour and reflection maps on both
    # attachment housings, while the lens and normal maps remain inherited.
    instance = 'SA2WeaponSet_CM901.sets.CM901_002_Evolution.' + base.split('.')[1] + '_Mat'
    package, index = lib.lookup(instance)
    values = loadout_audio.tagged(package, index, 'TextureParameterValues', array=True)
    return {v['ParameterName']: package.path(v['ParameterValue']) for v in values}


def write_sight(lib, out, rifle, part, info, mounts, batches, images, metals, laser=None):
    sight, = loadout_audio.tagged(rifle, part, 'Meshes', array=True)
    mesh = rifle.path(sight['Mesh1P'])
    socket, = [s for s in info['optic_sockets'] if s['mesh'] == mesh.split('.')[1]]
    if mesh == 'DotSight_00.DotSight_000_L0':
        dot, tris, _, points = lod(lib, mesh, 232, 267647, 12036, 3741)
        # Sections 0 and 1 are exterior/interior glass.
        glass, housing = tris[:162], tris[162:]
    elif mesh == 'DotSight_00.DotSight_002_L0':
        dot, tris, _, points = lod(lib, mesh, 215, 116864, 5568, 1621)
        # The open reflex has a single lens in its final section.
        glass, housing = tris[-18:], tris[:-18]
    else:
        raise ValueError('Unexpected optic ' + mesh)
    mount = mounts[sight['Socket']]
    dot[:, :3] += mount
    eye = mount + points[socket['BoneName']] + socket['RelativeLocation']
    if 'RelativeRotation' in socket:
        # The reflex camera points slightly down. Keep the bore parallel
        # to the shot ray by translating to its point on the lens plane.
        pitch, yaw, roll = socket['RelativeRotation']
        if yaw or roll:
            raise ValueError('Unexpected sideways sight alignment')
        eye[2] += np.tan(pitch * np.pi / 32768) * -socket['RelativeLocation'][0]
    batches.append(('housing', dot[housing.ravel()]))
    batches.append(('glass', dot[glass.ravel()]))
    metals.append(mesh.removesuffix('_L0'))
    images['glass'] = Image.new('RGB', (4, 4), (133, 181, 195))
    overrides = {}
    if laser:
        side, = loadout_audio.tagged(rifle, laser, 'Meshes', array=True)
        name = rifle.path(side['Mesh1P'])
        lamp, faces, _, points = lod(lib, name, 146, 94471, 4659, 1306)
        lamp[:, :3] += mounts[side['Socket']]
        batches.append(('laser', lamp[faces.ravel()]))
        metals.append(name.removesuffix('_L0'))
        overrides = {base: evolution_material(lib, base) for base in metals}
        images['laser'] = lib.pixels(overrides[metals[1]]['DiffuseTexture'], 1024)
        images['housing'] = lib.pixels(overrides[metals[0]]['DiffuseTexture'], 1024)
        effect = laser_material(lib, name, mounts[side['Socket']], points)
    else:
        images['housing'] = lib.pixels(metals[-1] + '_D', 1024)
    out.mkdir(parents=True, exist_ok=True)
    models.write(None, out / 'sight.bin', [batches], images)
    (out / 'sight.txt').write_text(' '.join(map(str, -eye)) + '\n')
    # The supplied DXT5 normals carry X in alpha and Y in green. Keep
    # specular intensity and gloss in the other two channels.
    with (out / 'metal.bin').open('wb') as dest:
        reflections = []
        for base in metals:
            normal = lib.pixels(base + '_N', 2048)
            spec = lib.pixels(overrides[base]['SpecularTexture'] if base in overrides else base + '_S', 2048)
            if normal.size != spec.size or normal.mode != 'RGBA':
                raise ValueError('Unexpected sight surface maps')
            packed = Image.merge('RGBA', (normal.getchannel('A'), normal.getchannel('G'),
                                          spec.getchannel('A'), spec.convert('L')))
            dest.write(pack('<II', *packed.size))
            dest.write(packed.tobytes())
            if base in overrides:
                reflections.append(spec.convert('RGB').tobytes())
        if laser:
            dest.write(effect)
            # Retain the legacy luminance channel above, then supply the
            # actual coloured metal response at the same resolution.
            dest.write(b'CS01')
            dest.writelines(reflections)
    print('Sight offset', -eye)


def build(content, root):
    lib = warehouse.Library(content)
    info = secondary.m4_parts(content)
    rifle = models.Package(content / secondary.ARCH / 'Weapons/SA2Weapon_M4A1.upk')
    rail, faces, joints, mounts = lod(lib, info['rail'], 874, 428267, 19797, 5964)
    if not np.all(joints[faces] == joints[faces[:, :1]]):
        raise ValueError('Mixed rail bone weights')
    # The front sight retracts after 150 ms. The bolt follows rig joint 3.
    batches = [(f'rail{i}', rail[faces[joints[faces[:, 0]] == i].ravel()]) for i in range(3)]
    upper = 'AR_M4A1_Upper_00.AR_M4A1_Upper_000'
    images = {f'rail{i}': lib.pixels(upper + '_D', 1024 if not i else 512) for i in range(3)}
    write_sight(lib, root / 'rifles/M4A1', rifle, 91, info, mounts, batches, images, [upper])

    # CM901 includes the folded receiver in the animated gun. Its Evolution
    # set pairs reflex sight 002 with laser 000 on two different sockets.
    cm = models.Package(content / secondary.ARCH / 'Weapons/SA2Weapon_CM901.upk')
    mounts = sockets(*mesh_data(lib, 'AR_CM901_Upper_00.AR_CM901_Upper_000_L0_Flip'))
    write_sight(lib, root / 'CM901', cm, 69, info, mounts, [], {}, [], laser=62)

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
