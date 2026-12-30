"""Convert single-shot Cascade bursts and LOD0 firearm sockets from the local SA2 content."""
from pathlib import Path
import argparse

import numpy as np

if __package__:
    from . import particles as fx, loadout_audio
else:
    import particles as fx
    import loadout_audio


# First-person and remote flashes followed by first-person and remote casings.
SYSTEMS = (21550, 21551, 21557, 21558, 21566, 21567, 21568, 21569)
TEXTURES = {-272: 2840, -273: 2841, -262: 2823, -277: 2860, -301: 2890,
            -304: 2899, -305: 2900, 13886: 22547, 13887: 22548}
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


def bursts(pkg, index):
    props = lambda i: pkg.properties(i)[0]
    for emitter, in fx._array(props(index)['Emitters'], 'i'):
        lod = props(fx._array(props(emitter)['LODLevels'], 'i')[0][0])
        req = props(lod['RequiredModule'])
        material = req.get('Material')
        if not lod.get('bEnabled', True) or lod.get('TypeDataModule') or material == -258:
            continue  # mesh and refractive effects require separate renderers
        sheet = TEXTURES[material]
        spawn = lod['SpawnModule']
        burst, = loadout_audio.tagged(pkg, spawn, 'BurstList', array=True)
        if burst['Time'] != 0 or burst['Count'] not in (1, 2):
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
    if grid != req.get('SubImages_Vertical', 1):
        raise ValueError('Unexpected sheet layout')
    number = rng.integers(max(1, burst['CountLow']), burst['Count'] + 1)
    for _ in range(number):
        velocity = sum((fx.draw(v, rng, {}) for v in fields.get('StartVelocity', [])), np.zeros(3))
        base = [emitter, sheet, grid, get('Lifetime').flat[0], get('StartRotation').flat[0] * 2*np.pi,
                get('StartRotationRate').flat[0] * 2*np.pi, *vec('StartLocation'), *velocity,
                *vec('Acceleration')]
        keys = np.ones((len(fx.SAMPLES), 7))
        size = get('StartSize') * get('SizeScale', 1.) * get('LifeMultiplier', 1.)
        keys[:, :2] = np.abs(size[..., :2])
        if req.get('ScreenAlignment') != 'PSA_Rectangle':
            keys[:, 1] = keys[:, 0]
        keys[:, 2:5] = get('ColorOverLife', 1.)
        keys[:, 5:6] = get('AlphaOverLife', 1.)
        if 'Random' in req.get('InterpolationMethod', ''):
            keys[:, 6] = rng.integers(grid * grid)
        else:
            keys[:, 6:7] = np.clip(get('SubImageIndex'), 0, grid*grid-1)
        data = np.r_[base, keys.ravel()]
        if len(data) != 106 or not np.isfinite(data).all() or not 0 < base[3] <= 1:
            raise ValueError(f'Invalid layer {emitter}')
        yield ' '.join(f'{x:.8g}' for x in data)


def build(content=fx.SOURCE, out=fx.ROOT/'build/assets/weapon-fx'):
    out.mkdir(parents=True, exist_ok=True)
    wp = fx.Package(content/'FX/Weapon_FX/Weapon_FX_01.upk')
    env = fx.Package(content/'FX/Env_FX/Env_FX_01.upk')
    for i in sorted(TEXTURES.values()):
        source = wp if i >= 22000 else env
        fx.save(out, str(i), fx.texture(source, source.exports[i].name))
    rng = np.random.default_rng(870109)
    with (out/'bursts.txt').open('w', encoding='ascii', newline='\n') as table:
        print('WF01', VARIANTS, file=table)
        for socket in sockets(content):
            print(*socket, file=table)
        for system in SYSTEMS:
            layers = list(bursts(wp, system))
            if not layers:
                raise ValueError('Missing sprite layers for ' + str(system))
            for variant in range(VARIANTS):
                rows = [row for layer in layers for row in sample(layer, rng)]
                print(system, variant, len(rows), file=table)
                for row in rows:
                    print(row, file=table)
        print('AK47', file=table)
        for socket in ak_sockets(content):
            print(*socket, file=table)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=fx.SOURCE)
    parser.add_argument('--out', type=Path, default=fx.ROOT/'build/assets/weapon-fx')
    build(**vars(parser.parse_args()))
