#!/usr/bin/env python3
"""Bake continuous SA2 Cascade fire and smoke emitters for the map renderer."""
import argparse
from collections import Counter
from pathlib import Path
import re

import numpy as np

if __package__:
    from .blood import structs, curve
    from .level import Package, _array, _placement, matrix
    from .models import ROOT, SOURCE
    from .ui import save, texture
else:
    from blood import structs, curve
    from level import Package, _array, _placement, matrix
    from models import ROOT, SOURCE
    from ui import save, texture


# Env_FX_01 material export -> texture exports in shader sampler order.
MATERIALS = {
    38: (2861, 2863, 2803), 39: (2861, 2803, 2811, 2812), 40: (2813, 2812, 2823),
    98: (2864, 2870), 102: (2886,), 109: (2910, 2849, 2850), 110: (2911, 2849, 2850),
    114: (2894,), 115: (2895,), 116: (2897,), 126: (2912,), 130: (2908,), 131: (2894,),
}
SAMPLES = np.linspace(0, 1, 13)
FIELDS = {'Rate', 'Lifetime', 'StartVelocity', 'StartSize', 'StartLocation', 'StartRadius',
          'StartHeight', 'Acceleration', 'StartRotation', 'StartRotationRate', 'ColorOverLife',
          'AlphaOverLife', 'SizeScale', 'LifeMultiplier', 'SubImageIndex'}


def distribution(p, index, raw):
    obj = structs(p, index, raw).get('Distribution')
    if not obj:
        return {}
    e = p.exports[obj]
    d, end = p.tags(e.offset + 8, e.offset + e.size)
    if end != e.offset + e.size:
        raise ValueError(f'Truncated distribution {obj}')
    if 'ConstantCurve' in d:
        keys = curve(p, obj, d['ConstantCurve'])
        if keys:
            times, values = zip(*keys)
            v = np.asarray(values, float).reshape(len(times), -1)
            d['samples'] = np.column_stack([np.interp(SAMPLES, times, col) for col in v.T])
    return d


def layers(pkg, index, materials):
    """Read enabled, looping sprite layers of the first particle LOD."""
    for emitter, in _array(pkg.properties(index)[0]['Emitters'], 'i'):
        first = _array(pkg.properties(emitter)[0]['LODLevels'], 'i')[0][0]
        lod = pkg.properties(first)[0]
        req = pkg.properties(lod['RequiredModule'])[0]
        mat = materials.get(pkg.path(req.get('Material', 0)))
        if not mat or not lod.get('bEnabled', True) or req.get('EmitterLoops', 0):
            continue
        fields = {}
        for module in [lod['SpawnModule'], *(i for i, in _array(lod['Modules'], 'i'))]:
            d = pkg.properties(module)[0]
            if not d.get('bEnabled', True):
                continue
            for key in FIELDS.intersection(d):
                value = distribution(pkg, module, d[key])
                if key == 'StartVelocity':
                    fields.setdefault(key, []).append(value)
                else:
                    fields[key] = value
            if 'DynamicParams' in d:
                for slot, param in enumerate(structs(pkg, module, d['DynamicParams'], True)):
                    fields[slot] = distribution(pkg, module, param['ParamValue'])
        yield emitter, mat, req, fields


def draw(d, rng, params):
    """Resolve a Cascade distribution to one scalar/vector or its sampled age curve."""
    if 'samples' in d:
        value = d['samples']
    elif 'ParameterName' in d:
        v = params.get(d['ParameterName'], d.get('Constant', 0.))
        lo, hi = d.get('MinInput', 0.), d.get('MaxInput', 1.)
        frac = np.clip((np.asarray(v) - lo) / np.maximum(np.subtract(hi, lo), 1.e-8), 0., 1.)
        a, b = d.get('MinOutput', 0.), d.get('MaxOutput', 1.)
        value = a + frac * np.subtract(b, a)
    elif 'Min' in d or 'Max' in d:
        # Some assets serialize the endpoints in reverse order.
        a, b = d.get('Min', 0.), d.get('Max', 0.)
        delta = np.subtract(b, a)
        value = a + rng.random(np.shape(delta)) * delta
    else:
        value = d.get('Constant', 0.)
    value = np.asarray(value, float)
    if d.get('LockedAxes') in ('EDVLF_XYZ', 'EDVLF_XY') and value.ndim:
        value = value.copy()
        value[..., 1] = value[..., 0]
        if d['LockedAxes'] == 'EDVLF_XYZ':
            value[..., 2] = value[..., 0]
    return value


def particles(actor, layer, transform, detail, distance, params, rng):
    emitter, mat, required, fields = layer

    def get(key, default=0.):
        return draw(fields[key], rng, params) if key in fields else np.asarray(default)

    def scalar(key):
        return get(key).flat[0]

    def vector(key):
        return np.broadcast_to(get(key), (len(SAMPLES), 3))[0]

    rate = scalar('Rate')
    if rate <= 0:
        return
    life = fields['Lifetime']
    longest = max(scalar('Lifetime'), life.get('Min', 0), life.get('Max', 0))
    if longest <= 0:
        return
    # Stagger births at the authored rate and keep a full lifespan of samples in flight.
    count = int(np.ceil(rate * max(longest, 1.)))
    if count > 512:
        raise ValueError(f'Unexpected particle budget {count} for emitter {emitter}')
    period = count / rate
    phase = rng.uniform(0, period)
    columns, rows = [required.get('SubImages_'+k, 1) for k in ('Horizontal', 'Vertical')]
    align = required.get('ScreenAlignment', 'PSA_Square')
    basis, center = transform[:, :3], transform[:, 3]
    scale = np.linalg.norm(basis, axis=0)
    local = required.get('bUseLocalSpace', False)
    for n in range(count):
        lifetime = scalar('Lifetime')
        if lifetime <= 0:
            continue
        angle = rng.random() * np.pi * 2
        radius = np.sqrt(rng.random()) * scalar('StartRadius')
        offset = np.array([np.cos(angle)*radius, np.sin(angle)*radius,
                           rng.uniform(-.5, .5) * scalar('StartHeight')])
        position = center + basis @ (vector('StartLocation') + offset)
        velocity = np.zeros(3)
        for v in fields.get('StartVelocity', []):
            velocity += draw(v, rng, params)
        velocity = basis @ velocity
        acceleration = vector('Acceleration')
        if local:
            acceleration = basis @ acceleration
        header = [actor, emitter, mat, columns, rows, int(align == 'PSA_Velocity'), detail, distance,
                  *position, *velocity, *acceleration, lifetime, period, (phase+n/rate) % period,
                  scalar('StartRotation') * np.pi*2, scalar('StartRotationRate') * np.pi*2]
        keys = np.ones((len(SAMPLES), 11))
        size = get('StartSize') * get('SizeScale', 1.) * get('LifeMultiplier', 1.) * scale
        keys[:, :2] = np.abs(size[..., :2])
        if align == 'PSA_Square':
            keys[:, 1] = keys[:, 0]
        keys[:, 2:5] = get('ColorOverLife', 1.)
        keys[:, 5:6] = get('AlphaOverLife', 1.)
        if 'Random' in required.get('InterpolationMethod', ''):
            keys[:, 6] = rng.integers(columns * rows)
        else:
            keys[:, 6:7] = np.clip(get('SubImageIndex'), 0, columns*rows-1)
        for j in range(4):
            keys[:, 7+j:8+j] = get(j, 1.)
        row = np.r_[header, keys.ravel()]
        if not np.isfinite(row).all():
            raise ValueError(f'Invalid particles for emitter {emitter}')
        yield ' '.join(f'{x:.8g}' for x in row)


def placements(directory, templates):
    for path in sorted(directory.glob('*.umap')):
        p = Package(path)
        for i, e in p.exports.items():
            if e.kind != 'Emitter':
                continue
            a = p.properties(i)[0]
            cid = a.get('ParticleSystemComponent')
            if not cid or a.get('bHidden'):
                continue
            c = p.properties(cid)[0]
            name = p.path(c.get('Template', 0))
            if not c.get('bAutoActivate', True) or c.get('HiddenGame') or not templates.get(name):
                continue
            transform = np.array(matrix(_placement(e, a)))
            transform[:, 3] += transform[:, :3] @ c.get('Translation', (0, 0, 0))
            transform[:, :3] *= np.array(c.get('Scale3D', (1, 1, 1))) * c.get('Scale', 1.)
            params = {}
            for v in structs(p, cid, c['InstanceParameters'], True) if c.get('InstanceParameters') else ():
                key = v['ParamType'].removeprefix('PSPT_')
                if key in ('Scalar', 'Vector'):
                    params[v['Name']] = v[key]
            detail = {'DM_Medium': 1, 'DM_High': 2}.get(c.get('DetailMode'), 0)
            distance = c.get('CachedMaxDrawDistance', 0.)
            for layer in templates[name]:
                rng = np.random.default_rng([i, layer[0]])
                yield from particles(i, layer, transform, detail, distance, params, rng)


def build(content, out):
    env = Package(next(content.rglob('Env_FX_01.upk')))
    names = {env.path(i): i for i in MATERIALS}
    textures = set()
    for mat, refs in MATERIALS.items():
        samples = {env.properties(i)[0].get('Texture') for i, e in env.exports.items()
                   if e.outer == mat and e.kind.startswith('MaterialExpression')}
        if not set(refs) <= samples:
            raise ValueError(f'Unexpected texture graph for {env.path(mat)}')
        textures.update(refs)
    templates = {}
    for stem in ('Level_FX_01', 'Level_FX_02'):
        p = Package(next(content.rglob(stem + '.upk')))
        for i, e in p.exports.items():
            if e.kind == 'ParticleSystem' and re.search('fire|flame|smoke|chimney', p.path(i), re.I):
                templates[p.path(i)] = list(layers(p, i, names))
    assets = out / 'particles'
    assets.mkdir(parents=True, exist_ok=True)
    for i in sorted(textures):
        save(assets, str(i), texture(env, env.exports[i].name))
    for directory in sorted((content/'Umap').iterdir()):
        if not directory.is_dir():
            continue
        folder = out if directory.name == 'WareHouse' else out / 'maps' / directory.name
        folder.mkdir(parents=True, exist_ok=True)
        rows = list(placements(directory, templates))
        used = Counter(int(row.split(' ', 3)[2]) for row in rows)
        with (folder/'particles.txt').open('w', encoding='ascii', newline='\n') as f:
            print('PS01', len(used), len(rows), file=f)
            for mat in sorted(used):
                ids = MATERIALS[mat]
                print(mat, *ids, *([0]*(4-len(ids))), file=f)
            for row in rows:
                print(row, file=f)
        print(directory.name, len(rows), 'sprites', dict(used))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=SOURCE)
    parser.add_argument('--out', type=Path, default=ROOT / 'build/assets')
    options = parser.parse_args()
    build(options.content, options.out)
