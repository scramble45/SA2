#!/usr/bin/env python3
"""Export local SA2 hit effect images and the source parameters for their playback."""
import argparse
import json
from pathlib import Path
import struct

import numpy as np
from PIL import Image

if __package__:
    from .level import Package, _array
    from .ui import Bits, Sprites, gfx_tags, save, texture, u16
else:
    from level import Package, _array
    from ui import Bits, Sprites, gfx_tags, save, texture, u16

GAME = Path('work/SuddenAttack2/SA2Game')
OUT = Path('build/assets/blood')


def structs(p, i, buf, array=False):
    """Read inline property structs, including Cascade distribution parameters."""
    e = p.exports[i]
    pos = p.data.index(buf, e.offset, e.offset + e.size)
    count = 1
    if array:
        count, = struct.unpack_from('<I', buf)
        pos += 4
    rows = []
    for _ in range(count):
        row, pos = p.tags(pos, e.offset + e.size)
        rows.append(row)
    return rows if array else rows[0]


def curve(p, i, data):
    d = structs(p, i, data)
    if not d.get('Points'):
        return []
    return [(pt['InVal'], pt['OutVal']) for pt in structs(p, i, d['Points'], True)]


def distribution(p, i, data):
    idx = structs(p, i, data).get('Distribution')
    if not idx:
        return {}
    e = p.exports[idx]
    d, end = p.tags(e.offset + 8, e.offset + e.size)
    if end != e.offset + e.size:
        raise ValueError(f'Bad distribution export {idx}')
    if 'ConstantCurve' in d:
        return curve(p, idx, d['ConstantCurve'])
    return {k: v for k, v in d.items() if k in ('Min', 'Max', 'Constant')}


def emitters(p, system):
    """Read the active first LOD and material override, ignoring disabled modules."""
    for i, in _array(p.properties(system)[0]['Emitters'], 'i'):
        level = next(iter(_array(p.properties(i)[0]['LODLevels'], 'i')))[0]
        lod = p.properties(level)[0]
        required = p.properties(lod['RequiredModule'])[0]
        spawn = p.properties(lod['SpawnModule'])[0]
        row = dict(system=system, emitter=i, material=p.path(required['Material']),
                   duration=required['EmitterDuration'], loops=required['EmitterLoops'],
                   columns=required.get('SubImages_Horizontal', 1),
                   rows=required.get('SubImages_Vertical', 1),
                   interpolation=required.get('InterpolationMethod'),
                   burst=structs(p, lod['SpawnModule'], spawn['BurstList'], True),
                   rate=distribution(p, lod['SpawnModule'], spawn['Rate']))
        for j, in _array(lod['Modules'], 'i'):
            d = p.properties(j)[0]
            if not d.get('bEnabled', True):
                continue
            if 'MeshMaterials' in d:
                row['material'] = p.path(next(iter(_array(d['MeshMaterials'], 'i')))[0])
            for key in ('Lifetime', 'StartSize', 'StartVelocity', 'ColorOverLife', 'AlphaOverLife',
                        'Acceleration', 'SubImageIndex'):
                if key in d:
                    row[key] = distribution(p, j, d[key])
        yield row


def hud_timeline(p):
    """Decode the scale and alpha recorded in the directional HUD sprite."""
    d = p.properties(58)[0]['RawData']
    fps = u16(d, 12+(5 + 4*(d[12] >> 3)+7)//8)/256
    raw, = [t for kind, t in gfx_tags(p, 'SA2HUD_HitDirection') if kind == 39 and u16(t) == 7]
    pos, scale, alpha = 4, 1, 1
    frames = []
    while pos < len(raw):
        kind, size = divmod(u16(raw, pos), 64)
        pos += 2
        if not kind:
            break
        if size == 63:
            size, = struct.unpack_from('<I', raw, pos)
            pos += 4
        data = raw[pos:pos+size]
        pos += size
        if kind == 1:
            frames.append([scale, alpha])
        elif kind == 26 and data[0] & 4:
            r = Bits(data[5:] if data[0] & 2 else data[3:])
            scale = r.get(r.get(5), True)/65536 if r.get(1) else 1
        elif kind == 26 and data[0] & 8:
            r = Bits(data[3:])
            if r.get(2) != 1:
                raise ValueError('Unexpected HUD color transform')
            n = r.get(4)
            alpha = [r.get(n, True)/256 for _ in range(4)][3]
    if len(frames) != u16(raw, 2):
        raise ValueError('HUD frame count mismatch')
    return dict(fps=fps, frames=frames)


def instance(p, i):
    d = p.properties(i)[0]
    params = {}
    for item in structs(p, i, d['ScalarParameterValues'], True):
        params[item['ParameterName']] = dict(cycle=item['CycleTime'], normalized=item['bNormalizeTime'],
                                            points=curve(p, i, item['ParameterValueCurve']))
    # A time-varying instance can replace the parent material's texture sample.
    samples = {}
    for j, e in p.exports.items():
        if e.outer == d['Parent'] and e.kind.startswith('MaterialExpressionTextureSample'):
            sample = p.properties(j)[0]
            tex = sample['Texture']
            if p.exports[tex].name != 'T_Mask_01':
                samples[sample.get('ParameterName', '')] = p.path(tex)
    if d.get('TextureParameterValues'):
        for item in structs(p, i, d['TextureParameterValues'], True):
            samples[item['ParameterName']] = p.path(item['ParameterValue'])
    tex, = samples.values()
    return dict(export=i, material=p.path(i), parent=p.path(d['Parent']), curves=params, texture=tex)


def rgba(rgb, alpha):
    return Image.fromarray(np.rint(np.clip(np.dstack((rgb, alpha)), 0, 1)*255).astype('u1'))


def decal(image, offset):
    """Express UE3's white-neutral modulate color as straight RGBA over white."""
    rgb = np.asarray(image, dtype='f4')[:, :, :3]/255
    multiplier = np.clip(rgb**2.2 + offset, 0, 1)**(1/2.2)
    alpha = 1-multiplier.min(axis=2)
    color = 1-(1-multiplier)/np.maximum(alpha[:, :, None], 1e-6)
    return rgba(color, alpha)


def particles(p, systems):
    """Bake a representative forward-facing sprite for each adult material."""
    def channel(name, size=256, tiling=1, bias=0):
        data = np.asarray(texture(p, name), dtype='f4')/255
        # Use the same wrapped UVs for the particle color and its noise mask.
        u = ((np.arange(size)+.5)*tiling/size+bias) % 1
        return data[(u*data.shape[0]).astype(int)[:, None], (u*data.shape[1]).astype(int)]

    def tint(i):
        return np.asarray(systems[i]['ColorOverLife'][0][1], dtype='f4')

    def peak(i):
        return max(v for _, v in systems[i]['AlphaOverLife'])

    # M_BloodSpray_Mesh_02 reads a random 2x2 cell, never a 4-frame animation.
    yield 'spray', texture(p, 'T_Blood_Red_Allpha_01_512')
    # M_Blood_Chunks_Masked_02, translucent puff.
    gibs = channel('T_Camera_BloodGibs_01')[:, :, :3]
    fog = channel('T_Smoke_11')[:, :, 0]
    dust = channel('T_Dust_06')[:, :, 0]
    alpha = 3*(.6*fog + .2*dust)
    yield 'hit', rgba(gibs*tint(21101)**(1/2.2), alpha*peak(21101))
    # M_Blood_Chunks_Masked_01, sample the moving UV parameter at fixed offsets.
    smoke = channel('T_Smoke_06')[:, :, 0]
    for name, i, bias in [('dot', 21100, 0), ('streak', 21104, .75), ('head', 21105, .5)]:
        rgb = channel('T_Camera_BloodGibs_01', tiling=.6, bias=bias)[:, :, :3]
        mask = channel('T_Env_03_tile', tiling=.6, bias=bias)[:, :, 0]
        yield name, rgba(rgb*(.6*tint(i))**(1/2.2), 1.1*smoke*mask*peak(i) >= .4)
    # M_Dot_Blood_02 uses a flare mask over the tinted, tiled gibs texture.
    flare = channel('T_Flare_21', 128)[:, :, :1]
    rgb = channel('T_Camera_BloodGibs_01', 128, 3)[:, :, :3]
    alpha = 4*channel('T_Flare_02', 128)[:, :, 0]*channel('T_Flare_22', 128)[:, :, 0]
    yield 'spot', rgba(((flare**8.8 + rgb**4.4)*tint(21102))**(1/2.2), alpha*peak(21102))


def build(game, out):
    out.mkdir(exist_ok=True, parents=True)
    content = game/'Content/SA-RE'

    def package(name):
        path, = content.rglob(name+'.upk')
        return Package(path)

    script = Package(game/'Script/SA2Game.u')
    d = script.properties(13601)[0]
    refs = [i for i, in _array(d['BloodSplatterDecalMaterial'], 'i')]
    refs.extend([d['BloodSplatterFloorDecalMaterial'], d['BloodShowerDecalMaterial']])
    names = ['wall0', 'wall1', 'wall2', 'wall3', 'floor', 'body']
    env = package('Env_FX_01')
    report = dict(world={}, scenario={})
    materials = {env.path(i): i for i, e in env.exports.items() if e.kind == 'MaterialInstanceTimeVarying'}
    if len(refs) != len(names):
        raise ValueError('Unexpected number of blood decal materials')
    for name, ref in zip(names, refs):
        idx = materials[script.path(ref)]
        record = report['world'][name] = instance(env, idx)
        img = texture(env, record['texture'].split('.')[-1])
        save(out, name, decal(img, .06 if 'Alpha-Ani' in record['curves'] else .025))
    # Animated reveal mask for wall2. Sample V + 0.1 * Alpha-Ani, clamped.
    mask = texture(env, 'T_Mask_01').getchannel('R')
    reveal = Image.new('RGBA', mask.size, 'white')
    reveal.putalpha(mask)
    save(out, 'reveal', reveal)
    screen = package('Level_FX_02')
    for i, side in enumerate(('down', 'left', 'right', 'up')):
        name = 'hud-'+side
        record = report['scenario'][name] = instance(screen, 4534+i)
        save(out, name, texture(screen, record['texture'].split('.')[-1]))
    del screen
    hud = package('SA2HUD')
    report['pvp'] = hud_timeline(hud)
    save(out, 'direction', Sprites(hud, 'SA2HUD_HitDirection')[1])
    del hud

    info = package('BloodInfo')
    fx = package('Weapon_FX_01')
    report['templates'] = {}
    for i in (1, 2):
        row = structs(info, i, info.properties(i)[0]['DefaultBloodEffect'])
        templates = {}
        for body in structs(info, i, row['BodyBloodEffects'], True):
            item, = structs(info, i, body['BloodEffects'], True)
            templates[body['BodyIndex']] = info.path(item['Template'])
        report['templates'][info.exports[i].name] = templates
    if set(report['templates']['BloodInfoAdult'].values()) != {fx.path(21510), fx.path(21511)}:
        raise ValueError('Unexpected adult hit particle systems')
    systems = {row['emitter']: row for i in (21510, 21511) for row in emitters(fx, i)}
    report['emitters'] = systems
    for name, image in particles(env, systems):
        save(out, name, image)
    (out/'source.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf8')
    return report


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--game', type=Path, default=GAME)
    ap.add_argument('--output', type=Path, default=OUT)
    args = ap.parse_args()
    build(args.game, args.output)
