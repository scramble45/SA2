"""Convert single-shot Cascade bursts and LOD0 firearm sockets from the local SA2 content."""
from pathlib import Path
import argparse

import numpy as np

if __package__:
    from .warehouse import geometry
    from . import particles as fx, loadout_audio
else:
    from warehouse import geometry
    import particles as fx
    import loadout_audio


# First-person and remote flashes followed by first-person and remote casings.
SYSTEMS = (21550, 21551, 21557, 21558, 21566, 21567, 21568, 21569)
SMG = (21562, 21563)
BIG_PISTOL = 21560
SNIPER = (21564, 21565, 21572, 21573)
EXTENDED = (21555, 21556, 21570, 21571, 21554, 21506, 21507)
TEXTURES = {-258: 2786, -272: 2840, -273: 2841, -262: 2823, -277: 2860, -301: 2890,
            -304: 2899, -305: 2900, -306: 2901, 13886: 22547, 13887: 22548,
            -271: 2839, -286: 2874, -309: 2907, 13888: 22549}
VARIANTS = 8


def sockets(content):
    base = content / 'Weapon/Weapon_Original/Weapon_Asset'
    for name, index, socket in [('AR_M4A1_Barrel_00', 47, 'MuzzleFlashSocket'),
                                ('AR_M4A1_Upper_00', 85, 'ShellEjectSocket'),
                                ('Pistol_USP45', 4, 'MuzzleFlashSocket'),
                                ('Pistol_USP45', 5, 'ShellEjectSocket'),
                                ('AR_M4A1_Upper_00', 89, 'MuzzleFlashLightSocket'),
                                ('Pistol_USP45', 6, 'MuzzleFlashLightSocket')]:
        path, = base.rglob(name + '.upk')
        pkg = fx.Package(path)
        props = pkg.properties(index)[0]
        if props['SocketName'] != socket or props['BoneName'] != ('World_Dummy' if index == 89 else 'Bone001'):
            raise ValueError('Changed muzzle or eject socket')
        yield props['RelativeLocation']


def ak_sockets(content):
    base = content / 'Weapon/Weapon_Original/Weapon_Asset'
    for part, index, name in [('Barrel', 45, 'MuzzleFlashSocket'), ('Upper', 62, 'ShellEjectSocket'),
                              ('Upper', 66, 'MuzzleFlashLightSocket')]:
        path, = base.rglob(f'AR_AK47_{part}_00.upk')
        pkg = fx.Package(path)
        props = pkg.properties(index)[0]
        if (pkg.exports[pkg.exports[index].outer].name != f'AR_AK47_{part}_000_L0'
                or props['SocketName'] != name
                or props['BoneName'] != ('World_Dummy' if index == 66 else 'Bone001')):
            raise ValueError(f'Unexpected AK47 {name}')
        yield props['RelativeLocation']


def mp5_sockets(content):
    base = content / 'Weapon/Weapon_Original/Weapon_Asset'
    for part, index, name in [('Barrel', 34, 'MuzzleFlashSocket'), ('Upper', 77, 'ShellEjectSocket'),
                              ('Upper', 80, 'MuzzleFlashLightSocket')]:
        path, = base.rglob(f'SMG_MP5_{part}_00.upk')
        pkg = fx.Package(path)
        props = pkg.properties(index)[0]
        if (pkg.exports[pkg.exports[index].outer].name != f'SMG_MP5_{part}_000_L0'
                or props['SocketName'] != name
                or props['BoneName'] != ('World_Dummy' if index == 80 else 'Bone001')):
            raise ValueError(f'Unexpected MP5 {name}')
        yield props['RelativeLocation']


def trg_sockets(content):
    base = content / 'Weapon/Weapon_Original/Weapon_Asset'
    for part, index, name in [('Barrel', 56, 'MuzzleFlashSocket'), ('Upper', 78, 'ShellEjectSocket'),
                              ('Lower', 45, 'MuzzleFlashLightSocket')]:
        path, = base.rglob(f'SR_TRG_{part}_00.upk')
        pkg = fx.Package(path)
        props = pkg.properties(index)[0]
        if (props['SocketName'] != name or props['BoneName'] != ('World_Dummy' if index == 45 else 'Bone001')
                or not pkg.path(pkg.exports[index].outer).endswith('_L0')):
            raise ValueError(f'Unexpected TRG21 {name}')
        yield props['RelativeLocation']


def bursts(pkg, index, explosion=False, level=0):
    props = lambda i: pkg.properties(i)[0]
    for emitter, in fx._array(props(index)['Emitters'], 'i'):
        lod = props(fx._array(props(emitter)['LODLevels'], 'i')[level][0])
        req = props(lod['RequiredModule'])
        material = req.get('Material')
        if not lod.get('bEnabled', True) or lod.get('TypeDataModule') or (explosion and material == -258):
            continue  # mesh effects and explosion distortion need separate handling
        sheet = (BLAST_TEXTURES if explosion else TEXTURES)[material]
        spawn = lod['SpawnModule']
        if explosion:
            rate = fx.distribution(pkg, spawn, props(spawn)['Rate']).get('Constant', 0)
            times = [(i + 1) / rate for i in range(round(rate * req.get('EmitterDuration', 1)))]
            variable = False
            if 'BurstList' in props(spawn):
                for item in loadout_audio.tagged(pkg, spawn, 'BurstList', array=True):
                    variable |= 0 < item['CountLow'] < item['Count']
                    times.extend([item['Time']] * item['Count'])
            burst = dict(Count=1, CountLow=1, times=times, variable=variable)
        else:
            burst, = loadout_audio.tagged(pkg, spawn, 'BurstList', array=True)
            if burst['Time'] != 0 or not 1 <= burst['Count'] <= 6:
                raise ValueError('Unsupported firing burst')
        fields = {}
        for module, in fx._array(lod['Modules'], 'i'):
            d = props(module)
            if not d.get('bEnabled', True):
                continue
            for key in fx.FIELDS.intersection(d):
                value = fx.distribution(pkg, module, d[key])
                if key == 'StartVelocity':
                    fields.setdefault(key, []).append(value)
                else:
                    fields[key] = value
        yield emitter, sheet, req, fields, burst


def sample(layer, rng):
    emitter, sheet, req, fields, burst = layer
    get = lambda key, default=0.: fx.draw(fields.get(key, {'Constant': default}), rng, {})
    vec = lambda key: np.broadcast_to(get(key), (len(fx.SAMPLES), 3))[0]
    grid = req.get('SubImages_Horizontal', 1)
    explosion = 'times' in burst
    rows = req.get('SubImages_Vertical', 1)
    if grid != rows and not (explosion and (grid, rows) in ((8, 4), (6, 4), (4, 1))):
        raise ValueError('Unexpected sheet layout')
    number = burst['Count']
    if burst['CountLow'] > 0:
        number = rng.integers(burst['CountLow'], number + 1)
    for _ in range(number):
        velocity = sum((fx.draw(v, rng, {}) for v in fields.get('StartVelocity', [])), np.zeros(3))
        base = [emitter, sheet, grid, get('Lifetime').flat[0], get('StartRotation').flat[0] * 2*np.pi,
                get('StartRotationRate').flat[0] * 2*np.pi, *vec('StartLocation'), *velocity,
                *vec('Acceleration')]
        if explosion:
            angle = rng.uniform(0, 2*np.pi)
            radius = np.sqrt(rng.random()) * get('StartRadius').flat[0]
            base[6] += rng.uniform(-.5, .5) * get('StartHeight').flat[0]
            base[7] += np.cos(angle) * radius
            base[8] += np.sin(angle) * radius
        keys = np.ones((len(fx.SAMPLES), 7))
        size = get('StartSize') * get('SizeScale', 1.) * get('LifeMultiplier', 1.)
        keys[:, :2] = np.abs(size[..., :2])
        if req.get('ScreenAlignment') != 'PSA_Rectangle':
            keys[:, 1] = keys[:, 0]
        keys[:, 2:5] = get('ColorOverLife', 1.)
        keys[:, 5:6] = get('AlphaOverLife', 1.)
        if 'Random' in req.get('InterpolationMethod', ''):
            keys[:, 6] = rng.integers(grid * rows)
        else:
            keys[:, 6:7] = np.clip(get('SubImageIndex'), 0, grid*rows-1)
        data = np.r_[base, keys.ravel()]
        if len(data) != 106 or not np.isfinite(data).all() or not 0 < base[3] <= (7 if explosion else 2):
            raise ValueError(f'Invalid layer {emitter}')
        yield ' '.join(f'{x:.8g}' for x in data)


BLAST_TEXTURES = {-318: 2920, -311: 2908, 13877: 2792, -262: 2823, -267: 2829, -300: 2888,
                  -260: 2789, -291: 2878, -281: 2861, -342: 2925, -341: 2920, -323: 2929,
                  -322: 2927, -317: 2916, -316: 2915, -298: 2896, -295: 2882,
                  -293: 2880, -286: 2874, -279: 2864, -278: 2861, -263: 2823, 13878: 2792}
BLAST_SYSTEMS = {'Stone': 21517, 'Metal': 21519, 'Wood': 21522, 'Clay': 21514,
                 'StagnantWater': 21520, 'Water': 21521}


FRACTURES = {'Stone': 21171, 'Wood': 21231, 'Clay': 21128, 'StagnantWater': 21201}


def fractures(wp, out):
    props = lambda i: wp.properties(i)[0]
    with (out/'fractures.txt').open('w', encoding='ascii', newline='\n') as table:
        print('FR01', VARIANTS, file=table)
        for mesh, material, sheet in [(22397, 13879, 22508), (22400, 13880, 22509)]:
            (name, _, vertices), = geometry(wp, mesh)
            if name != wp.path(material):
                raise ValueError('Unexpected fracture material')
            fx.save(out, str(sheet), fx.texture(wp, wp.exports[sheet].name))
            print(mesh, len(vertices), file=table)
            np.savetxt(table, vertices[:, :8], fmt='%.8g')
        for surface, emitter in FRACTURES.items():
            if (emitter,) not in fx._array(props(BLAST_SYSTEMS[surface])['Emitters'], 'i'):
                raise ValueError('Unexpected fracture system')
            lod = props(fx._array(props(emitter)['LODLevels'], 'i')[0][0])
            mesh = props(lod['TypeDataModule'])['Mesh']
            burst, = loadout_audio.tagged(wp, lod['SpawnModule'], 'BurstList', array=True)
            fields = {}
            for module, in fx._array(lod['Modules'], 'i'):
                d = props(module)
                if d.get('bEnabled', True):
                    for k in (fx.FIELDS | {'MaxCollisions', 'DampingFactor', 'DampingFactorRotation'}) & d.keys():
                        fields[k] = fx.distribution(wp, module, d[k])
            rng = np.random.default_rng(emitter)
            def get(k):
                return fx.draw(fields[k], rng, {})
            print(surface, mesh, file=table)
            for _ in range(VARIANTS):
                count = rng.integers(burst['CountLow'], burst['Count'] + 1)
                print(count, file=table)
                for _ in range(count):
                    hits = round(float(get('MaxCollisions'))) if 'MaxCollisions' in fields else 0
                    bounce = [*get('DampingFactor'), *get('DampingFactorRotation')] if hits else [0]*6
                    colors = np.broadcast_to(get('ColorOverLife'), (len(fx.SAMPLES), 3))
                    row = [float(get('Lifetime')), hits, *get('StartLocation'), *get('StartVelocity'),
                           *get('Acceleration'), *get('StartRotationRate'), *(get('StartSize') * get('SizeScale')),
                           *bounce, *colors.ravel()]
                    if len(row) != 62 or not np.isfinite(row).all():
                        raise ValueError('Invalid fracture particle')
                    print(*(f'{v:.8g}' for v in row), file=table)


WATER_MESHES = {'Water': (21223, 21215, 21225), 'StagnantWater': (21208, 21209, 21198)}


CHIP_EMITTERS = {'Stone': (21178,), 'Metal': (21193, 21187), 'Wood': (21235,), 'StagnantWater': (21207,)}


def mesh_particle(fields, rng):
    def get(k):
        return fx.draw(fields.get(k, {}), rng, {})
    keys = np.empty((len(fx.SAMPLES), 7))
    keys[:, :3] = get('StartSize') * get('LifeMultiplier')
    keys[:, 3:6] = get('ColorOverLife')
    keys[:, 6:7] = get('AlphaOverLife')
    row = [float(get('Lifetime')), *np.broadcast_to(get('StartLocation'), (3,)),
           *np.broadcast_to(get('StartVelocity'), (3,)), *np.broadcast_to(get('Acceleration'), (3,)),
           *get('StartRotation'), *keys.ravel()]
    if len(row) != 104 or not np.isfinite(row).all() or not np.any(keys[:, :3]):
        raise ValueError('Invalid mesh particle')
    return ' '.join(f'{v:.8g}' for v in row)


def chips(wp, env, out):
    props = lambda i: wp.properties(i)[0]
    fx.save(out, '2909', fx.texture(env, env.exports[2909].name))
    with (out/'chips.txt').open('w', encoding='ascii', newline='\n') as table:
        (material, _, vertices), = geometry(env, 2762)
        if material != env.path(133):
            raise ValueError('Unexpected debris mesh')
        print('CH01', VARIANTS, len(vertices), file=table)
        np.savetxt(table, vertices[:, [0, 1, 2, 6, 7]], fmt='%.8g')
        for surface, emitters in CHIP_EMITTERS.items():
            variants = [[] for _ in range(VARIANTS)]
            for emitter in emitters:
                if (emitter,) not in fx._array(props(BLAST_SYSTEMS[surface])['Emitters'], 'i'):
                    raise ValueError('Unexpected chip emitter')
                lod = props(fx._array(props(emitter)['LODLevels'], 'i')[0][0])
                req = props(lod['RequiredModule'])
                burst, = loadout_audio.tagged(wp, lod['SpawnModule'], 'BurstList', array=True)
                if (req.get('bUseLocalSpace') or burst['Time'] or req.get('EmitterDelay') or
                        wp.path(req['Material']) != material or
                        wp.path(props(lod['TypeDataModule'])['Mesh']) != env.path(2762)):
                    raise ValueError('Unexpected debris settings')
                fields = {}
                for module, in fx._array(lod['Modules'], 'i'):
                    d = props(module)
                    if d.get('bEnabled', True):
                        for k in fx.FIELDS.intersection(d):
                            fields[k] = fx.distribution(wp, module, d[k])
                # Engine.u export 18807, Default__ParticleModuleMeshRotation.
                if fields['StartRotation'].keys() == {'bIsDirty'}:
                    fields['StartRotation'] = {'Max': (1., 1., 1.)}
                rng = np.random.default_rng(emitter)
                for rows in variants:
                    low, count = burst['CountLow'], burst['Count']
                    if low > 0:
                        count = rng.integers(low, count + 1)
                    rows.extend(mesh_particle(fields, rng) for _ in range(count))
            print(surface, file=table)
            for rows in variants:
                print(len(rows), *rows, sep='\n', file=table)


def water_meshes(wp, env, out):
    props = lambda i: wp.properties(i)[0]
    for sheet in (2918, 2919, 2922):
        fx.save(out, str(sheet), fx.texture(env, env.exports[sheet].name))
    with (out/'water-mesh.txt').open('w', encoding='ascii', newline='\n') as table:
        print('WM01', VARIANTS, file=table)
        for mesh in (22398, 22399):
            (_, _, vertices), = geometry(wp, mesh)
            print(mesh, len(vertices), file=table)
            np.savetxt(table, vertices[:, [0, 1, 2, 6, 7]], fmt='%.8g')
        for surface, emitters in WATER_MESHES.items():
            for emitter in emitters:
                if (emitter,) not in fx._array(props(BLAST_SYSTEMS[surface])['Emitters'], 'i'):
                    raise ValueError('Unexpected water system')
                lod = props(fx._array(props(emitter)['LODLevels'], 'i')[0][0])
                req = props(lod['RequiredModule'])
                mesh = props(lod['TypeDataModule'])['Mesh']
                burst, = loadout_audio.tagged(wp, lod['SpawnModule'], 'BurstList', array=True)
                if not req['bUseLocalSpace'] or burst['Count'] != 1 or burst['Time'] != 0:
                    raise ValueError('Unexpected water emitter')
                fields = {}
                material = None
                for module, in fx._array(lod['Modules'], 'i'):
                    d = props(module)
                    if not d.get('bEnabled', True):
                        continue
                    if 'MeshMaterials' in d:
                        (material,), = fx._array(d['MeshMaterials'], 'i')
                    for k in fx.FIELDS.intersection(d):
                        fields[k] = fx.distribution(wp, module, d[k])
                if wp.path(material) != env.path(141 if mesh == 22398 else 143):
                    raise ValueError('Unexpected splash material')
                # Engine.u export 18959, DistributionStartSize on Default__ParticleModuleSize.
                if fields['StartSize'].keys() == {'bIsDirty'}:
                    fields['StartSize'] = {'Constant': (1., 1., 1.)}
                rng = np.random.default_rng(emitter)
                print(surface, mesh, req.get('EmitterDelay', 0.), file=table)
                for _ in range(VARIANTS):
                    print(mesh_particle(fields, rng), file=table)


def metal_trails(wp, out):
    props = lambda i: wp.properties(i)[0]
    def dist(i, key):
        return fx.distribution(wp, i, props(i)[key])
    def lod(i):
        return props(fx._array(props(i)['LODLevels'], 'i')[0][0])
    emitters = fx._array(props(BLAST_SYSTEMS['Metal'])['Emitters'], 'i')
    source = props(20396)
    if ((21185,) not in emitters or (21189,) not in emitters or
            source['SourceMethod'] != 'PET2SRCM_Particle' or
            props(21189)['EmitterName'] != source['SourceName'] or
            props(lod(21185)['RequiredModule'])['Material'] != 13890):
        raise ValueError('Unexpected metal ribbon system')
    for sheet in (22558, 22559, 22560):
        fx.save(out, str(sheet), fx.texture(wp, wp.exports[sheet].name))
    spacing = props(20217)['UnitScalar'] / dist(20217, 'SpawnPerUnit')['Constant']
    burst, = loadout_audio.tagged(wp, lod(21189)['SpawnModule'], 'BurstList', array=True)
    rng = np.random.default_rng(21185)
    def sample_field(i, key):
        return fx.draw(dist(i, key), rng, {})
    with (out/'metal-trails.txt').open('w', encoding='ascii', newline='\n') as table:
        print('MT01', VARIANTS, spacing, file=table)
        keys = np.column_stack([sample_field(19115, 'LifeMultiplier')[:, 0],
                                sample_field(16021, 'ColorOverLife'), sample_field(16021, 'AlphaOverLife')])
        np.savetxt(table, keys, fmt='%.8g')
        for _ in range(VARIANTS):
            count = rng.integers(burst['CountLow'], burst['Count'] + 1)
            print(count, file=table)
            for _ in range(count):
                # The source has both an initial location and a sphere module.
                axis = rng.normal(size=3)
                offset = sample_field(16970, 'StartLocation') + axis / np.linalg.norm(axis) * (
                    rng.random() ** (1/3) * sample_field(17288, 'StartRadius'))
                row = [*offset, round(float(sample_field(15792, 'MaxCollisions'))),
                       *sample_field(15792, 'DampingFactor'), float(sample_field(16547, 'Lifetime')),
                       sample_field(18617, 'StartSize')[0]]
                print(*(f'{v:.8g}' for v in row), file=table)


def explosion_lods(wp, out):
    props = lambda i: wp.properties(i)[0]
    with (out/'g400-lods.txt').open('w', encoding='ascii', newline='\n') as table:
        print('GL01', len(BLAST_SYSTEMS), VARIANTS, file=table)
        for surface, index in BLAST_SYSTEMS.items():
            distances = [v for v, in fx._array(props(index)['LODDistances'], 'f')]
            if len(distances) != 3 or not 0 == distances[0] < distances[1] < distances[2]:
                raise ValueError('Unexpected blast LOD distances')
            print(surface, *distances[1:], file=table)
            for level in (1, 2):
                rng = np.random.default_rng(index * 3 + level)
                def lod(emitter):
                    return props(fx._array(props(emitter)['LODLevels'], 'i')[level][0])
                def count(emitter):
                    if not emitter or not lod(emitter).get('bEnabled', True):
                        return 0
                    item, = loadout_audio.tagged(wp, lod(emitter)['SpawnModule'], 'BurstList', array=True)
                    lo, hi = item['CountLow'], item['Count']
                    return int(rng.integers(lo, hi + 1)) if lo > 0 else hi
                ring = 0
                if surface in WATER_MESHES:
                    modules = fx._array(lod(WATER_MESHES[surface][-1])['Modules'], 'i')
                    life, = [i for i, in modules if 'Lifetime' in props(i)]
                    ring = fx.distribution(wp, life, props(life)['Lifetime'])['Constant']
                layers = list(bursts(wp, index, explosion=True, level=level))
                for _ in range(VARIANTS):
                    fragments = count(FRACTURES.get(surface))
                    secondary = sum(count(e) for e in CHIP_EMITTERS.get(surface, ()))
                    spray = sum(count(e) << i for i, e in enumerate(WATER_MESHES.get(surface, ())))
                    particles = []
                    for layer in layers:
                        times = layer[-1]['times']
                        if layer[-1]['variable']:
                            times = times[:count(layer[0])]
                        for time in times:
                            delay = time + layer[2].get('EmitterDelay', 0.)
                            row, = sample(layer, rng)
                            particles.append(f'{delay:.8g} {row}')
                    print(fragments, secondary, spray, ring, len(particles), file=table)
                    for row in particles:
                        print(row, file=table)


def explosion(wp, env, out):
    explosion_lods(wp, out)
    metal_trails(wp, out)
    chips(wp, env, out)
    water_meshes(wp, env, out)
    fractures(wp, out)
    for i in sorted(set(BLAST_TEXTURES.values()) - set(TEXTURES.values())):
        fx.save(out, str(i), fx.texture(env, env.exports[i].name))
    for surface, index in BLAST_SYSTEMS.items():
        layers = list(bursts(wp, index, explosion=True))
        rng = np.random.default_rng(index)
        filename = 'g400.txt' if surface == 'Stone' else f'g400-{surface}.txt'
        with (out/filename).open('w', encoding='ascii', newline='\n') as table:
            print('G400', VARIANTS, file=table)
            for variant in range(VARIANTS):
                particles = []
                for layer in layers:
                    for time in layer[-1]['times']:
                        delay = time + layer[2].get('EmitterDelay', 0.)
                        row, = sample(layer, rng)
                        particles.append(f'{delay:.8g} {row}')
                print(len(particles), *particles, sep='\n', file=table)


def build(content=fx.SOURCE, out=fx.ROOT/'build/assets/weapon-fx'):
    out.mkdir(parents=True, exist_ok=True)
    wp = fx.Package(content/'FX/Weapon_FX/Weapon_FX_01.upk')
    env = fx.Package(content/'FX/Env_FX/Env_FX_01.upk')
    for i in sorted(TEXTURES.values()):
        source = wp if i >= 22000 else env
        fx.save(out, str(i), fx.texture(source, source.exports[i].name))
    # M_Grenade_Decal_03 modulates the scene with clamp(texture + 0.06).
    # Store its complement so black borders leave the framebuffer unchanged.
    decal = fx.texture(wp, 'T_Grenade_Decal_10').convert('RGB')
    fx.save(out, 'g400-scorch', decal.point(lambda x: max(0, 240 - x)))
    explosion(wp, env, out)
    rng = np.random.default_rng(870109)
    distortion_rng = np.random.default_rng(2786)
    with (out/'bursts.txt').open('w', encoding='ascii', newline='\n') as table:
        print('WF01', VARIANTS, file=table)
        for socket in sockets(content):
            print(*socket, file=table)
        def write_system(system):
            layers = list(bursts(wp, system))
            if not layers:
                raise ValueError('Missing sprite layers for ' + str(system))
            for variant in range(VARIANTS):
                rows = [row for layer in layers if layer[1] != 2786 for row in sample(layer, rng)]
                # Refract the background before drawing the translucent flash.
                rows[:0] = [row for layer in layers if layer[1] == 2786
                            for row in sample(layer, distortion_rng)]
                print(system, variant, len(rows), file=table)
                for row in rows:
                    print(row, file=table)
        for system in SYSTEMS:
            write_system(system)
        print('AK47', file=table)
        for socket in ak_sockets(content):
            print(*socket, file=table)

        print('TRG21', file=table)
        for socket in trg_sockets(content):
            print(*socket, file=table)
        for system in SNIPER:
            write_system(system)
        print('MP5', file=table)
        for socket in mp5_sockets(content):
            print(*socket, file=table)
        for system in SMG:
            write_system(system)
        print('PistolBig', file=table)
        write_system(BIG_PISTOL)
        print('Primaries', file=table)
        for system in EXTENDED:
            write_system(system)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=fx.SOURCE)
    parser.add_argument('--out', type=Path, default=fx.ROOT/'build/assets/weapon-fx')
    build(**vars(parser.parse_args()))
