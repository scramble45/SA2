#!/usr/bin/env python3
"""Export original footfalls and map the playable floors to physical materials."""
import argparse
from collections import Counter, defaultdict
from functools import lru_cache
import json
from pathlib import Path
import struct
from types import SimpleNamespace
import wave

import numpy as np

from level import Package
from map_art import pass_for
from warehouse import Library, geometry
import sfx

STEP = 16
Z_STEP = 4
CLASSES = ('Clay', 'Fabric', 'Glass', 'Metal', 'Plastic', 'Rubber', 'Snow',
           'StagWater', 'Stone', 'Wood')
MATERIALS = CLASSES + ('Water', 'StagnantWater')
CHANNELS = {name: i+1 for i, name in enumerate(MATERIALS)}


# SoundCue exports 4 and 5 route to one random node each. Cue 6 mixes three.
LADDER_NODES = {'ladderMetal': 44, 'ladderWood': 45, 'ladderDeltaA': 46,
                'ladderDeltaB': 47, 'ladderDeltaC': 48}


def sounds(content, output):
    bank = Package(content/'SA-RE/SA2_Snd/Snd_Original/Character/SA2_Char_Footstep.upk')
    rows = []
    for surface in CLASSES:
        for i in range(4):
            key = f'step{surface}{i}'
            name = f"SA2_Char_Footstep_Foot_{surface}_{'LR'[i%2]}_0{i//2+1}_Wav"
            sfx.save(output/(key+'.wav'), sfx.sound(bank, name))
            rows.append(f'{key} {bank.stem} {name}\n')
    for prefix, node in LADDER_NODES.items():
        children = bank.properties(node)[0]['ChildNodes']
        count = 8 if prefix.startswith('ladderDelta') else 2
        size, *waves = struct.unpack(f'<I{count}i', children)
        if size != count:
            raise ValueError('Invalid ladder cue')
        for i, index in enumerate(waves, 1):
            name = bank.exports[index].name
            key = f'{prefix}{i}'
            sfx.save(output/(key+'.wav'), sfx.sound(bank, name))
            rows.append(f'{key} {bank.stem} {name}\n')
    (output/'surfaces.txt').write_text(''.join(rows))
    print('Footstep clips', len(rows), flush=True)


def check_sounds(output):
    rows = [line.split() for line in (output/'surfaces.txt').read_text().splitlines()]
    expected = {f'step{surface}{i}' for surface in CLASSES for i in range(4)}
    for prefix in LADDER_NODES:
        expected.update(prefix + str(i) for i in range(1, 9 if prefix.startswith('ladderDelta') else 3))
    if len(rows) != len(expected) or {key for key, _, _ in rows} != expected:
        raise ValueError('Incomplete footstep bank')
    for key in expected:
        with wave.open(str(output/(key+'.wav'))) as wav:
            if (wav.getnchannels() != 2 or wav.getframerate() != sfx.RATE or wav.getsampwidth() != 2
                    or not any(wav.readframes(wav.getnframes()))):
                raise ValueError(f'Invalid footstep {key}')
    print('Verified', len(rows), 'footstep clips')


class Materials(Library):
    def __init__(self, content):
        super().__init__(content)
        self.types = {}
        p, _ = self.package('fx_physicsmaterial')
        for i, e in p.exports.items():
            if e.kind == 'PhysicalMaterial':
                ref = p.properties(i)[0]['PhysicalMaterialProperty']
                kind = p.properties(ref)[0].get('MaterialType')
                self.types[p.path(i).lower()] = CHANNELS.get(kind, 0)

    def channel(self, p, index):
        return self.types.get(p.path(index).lower(), 0)

    @lru_cache(maxsize=2048)
    def material(self, name):
        """Return a uniform surface or an indexed mask and its UV channel."""
        seen = set()
        while name and name not in seen:
            seen.add(name)
            try:
                p, idx = self.lookup(name)
            except KeyError:
                break
            d = p.properties(idx)[0]
            if (d.get('PhysMaterialMask') and d.get('BlackPhysicalMaterial')
                    and d.get('WhitePhysicalMaterial')):
                lo = self.channel(p, d.get('BlackPhysicalMaterial', 0))
                hi = self.channel(p, d.get('WhitePhysicalMaterial', 0))
                q, j = self.lookup(p.path(d['PhysMaterialMask']))
                mask = q.properties(j)[0]
                if mask.get('Format') == 'PF_A1' and 'SystemMemoryData' in mask:
                    width, height = mask['SizeX'], mask['SizeY']
                    buf = mask['SystemMemoryData']
                    size, = struct.unpack_from('<I', buf)
                    if size*8 != width*height or size+4 != len(buf):
                        raise ValueError(f'Incorrect PF_A1 dimensions in {name}')
                    bits = np.unpackbits(np.frombuffer(buf, 'u1', offset=4), bitorder='big')
                    # In these PC masks 1 marks the black material. For example
                    # the concrete in WareHouse surrounds small puddles of 0s.
                    data = np.where(bits.reshape(height, width), lo, hi).astype('u1')
                    return data, d.get('PhysMaterialMaskUVChannel', 0)
            if d.get('PhysMaterial'):
                return self.channel(p, d['PhysMaterial'])
            name = p.path(d.get('Parent', 0))
        return 0

    @lru_cache(maxsize=32)
    def coordinates(self, mesh, channel):
        """Use the WH02 LOD reader to extract a secondary channel without packing it."""
        p, idx = self.lookup(mesh)
        props, offset = p.properties(idx)
        props['LightMapCoordinateIndex'] = channel
        view = SimpleNamespace(exports=p.exports, data=p.data, path=p.path,
                               properties=lambda _: (props, offset))
        return {slot: v[:, 8:10].copy() for _, slot, v in geometry(view, idx)}

    def components(self, directory, sources):
        overrides = {}
        for source in sorted(sources):
            path = directory/(source+'.umap')
            self.files[source.lower()] = path
            p = Package(path)
            for i, e in p.exports.items():
                if e.kind not in ('StaticMeshComponent', 'InstancedStaticMeshComponent',
                                  'InteractiveFoliageComponent', 'TerrainComponent'):
                    continue
                material = p.properties(i)[0].get('PhysMaterialOverride')
                if material:
                    # WareHouse's original report identifies the actor by name.
                    key = p.exports[e.outer].name if directory.name == 'WareHouse' else i
                    overrides[source, key] = self.channel(p, material)
        return overrides


def raster(verts, limits):
    """Sample XY cell centers on upward triangles and interpolate Z and UV."""
    points = verts[:, :, :3]
    lo, hi = points.min(axis=1), points.max(axis=1)
    keep = ((lo <= limits[1]) & (hi >= limits[0])).all(axis=1)
    keep &= verts[:, :, 5].mean(axis=1) > .3
    if not keep.any():
        return
    v = verts[keep]
    base = v[:, 0, :3]
    a, b = v[:, 1, :3]-base, v[:, 2, :3]-base
    normal = np.cross(a, b)
    # Limit to walkable inclines. Authored mirrored placements can reverse winding.
    good = (normal[:, 2]**2 > normal[:, 0]**2 + normal[:, 1]**2)
    start = np.ceil(np.maximum(lo[keep, :2], limits[0, :2])/STEP).astype(int)
    end = np.floor(np.minimum(hi[keep, :2], limits[1, :2])/STEP).astype(int)
    size = end-start+1
    good &= (size > 0).all(axis=1)
    ids = np.flatnonzero(good)
    if not len(ids):
        return
    # Split large sets of projected triangle bounding rectangles into chunks.
    total = np.cumsum(size[ids, 0]*size[ids, 1])
    first = previous = 0
    while first < len(ids):
        stop = max(first+1, int(np.searchsorted(total, previous+131072)))
        group = ids[first:stop]
        count = size[group, 0]*size[group, 1]
        selected = np.repeat(group, count)
        offset = np.arange(len(selected))-np.repeat(total[first:stop]-count-previous, count)
        previous, first = total[stop-1], stop
        x = start[selected, 0]+offset%size[selected, 0]
        y = start[selected, 1]+offset//size[selected, 0]
        dx = x*STEP-base[selected, 0]
        dy = y*STEP-base[selected, 1]
        det = normal[selected, 2]
        s = (dx*b[selected, 1]-dy*b[selected, 0])/det
        t = (dy*a[selected, 0]-dx*a[selected, 1])/det
        z = base[selected, 2]+s*a[selected, 2]+t*b[selected, 2]
        inside = ((s >= -1e-5) & (t >= -1e-5) & (s+t <= 1.00001)
                  & (z >= limits[0, 2]) & (z <= limits[1, 2]))
        if inside.any():
            yield x[inside], y[inside], z[inside], v[selected[inside], :, 6:8], s[inside], t[inside]


def rectangles(cells):
    """Join cells along X and then merge identical horizontal runs along Y."""
    rows = defaultdict(list)
    for (x, y, z), (_, channel) in cells.items():
        rows[y, z, channel].append(x)
    runs = defaultdict(list)
    for (y, z, channel), xs in rows.items():
        xs.sort()
        start = xs[0]
        for i, x in enumerate(xs):
            if i == len(xs)-1 or xs[i+1] != x+1:
                runs[start, x+1, z, channel].append(y)
                if i+1 < len(xs):
                    start = xs[i+1]
    for (x1, x2, z, channel), ys in runs.items():
        ys.sort()
        first = ys[0]
        for i, y in enumerate(ys):
            if i == len(ys)-1 or ys[i+1] != y+1:
                yield (x1*STEP-STEP//2, first*STEP-STEP//2, x2*STEP-STEP//2,
                       y*STEP+STEP//2, z*Z_STEP, MATERIALS[channel-1])
                if i+1 < len(ys):
                    first = ys[i+1]


def build_map(materials, directory, source, output):
    report = json.loads((source/'warehouse.json').read_text())
    overrides = materials.components(directory, {a['source'] for a in report['actors']})
    vertices = np.memmap(source/'warehouse.bin', mode='r', dtype='u1')
    if bytes(vertices[:4]) != b'WH02':
        raise ValueError('Run the current level art exporter before building surfaces')
    nav = np.loadtxt(source/'navigation.txt', usecols=(0, 1, 2), ndmin=2)
    limits = np.array([nav.min(axis=0)-[192, 192, 128], nav.max(axis=0)+[192, 192, 384]])
    cells = {}
    for actor in report['actors']:
        key = actor['source'], actor.get('component', actor['actor'])
        override = overrides.get(key)
        for section in actor['sections']:
            # A cutout material changes the render pass of a solid walkway.
            # Its collision and physical material still span the mesh section.
            structural = (section['layer'] == 2 and
                          pass_for(actor['mesh'], section['material']) == 1)
            if section['layer'] != 1 and not structural:
                continue
            mat = override if override is not None else materials.material(section['material'])
            if not mat:
                continue
            view = np.frombuffer(vertices, '<f4', 10*section['vertices'], section['offset']).reshape(-1, 3, 10)
            masked = isinstance(mat, tuple)
            if masked:
                mat, uv_channel = mat
                if uv_channel:
                    data = materials.coordinates(actor['mesh'], uv_channel)[section['slot']]
                    view = view.copy()
                    view[:, :, 6:8] = data.reshape(-1, 3, 2)
            for x, y, z, uv, s, t in raster(view, limits):
                if masked:
                    u = uv[:, 0]+(uv[:, 1]-uv[:, 0])*s[:, None]+(uv[:, 2]-uv[:, 0])*t[:, None]
                    tx, ty = np.floor((u % 1)*mat.shape[::-1]).astype(int).T
                    channels = mat[ty, tx]
                else:
                    channels = np.full(len(x), mat, dtype='u1')
                priority = 2 if override else 1
                for ix, iy, iz, channel in zip(x.tolist(), y.tolist(), np.rint(z/Z_STEP).astype(int).tolist(),
                                                 channels.tolist()):
                    if channel and cells.get((ix, iy, iz), (0,))[0] < priority:
                        cells[ix, iy, iz] = priority, channel
    rows = sorted(rectangles(cells))
    (output/(directory.name+'.surfaces')).write_text(''.join(' '.join(map(str, row))+'\n' for row in rows))
    print(directory.name, len(rows), 'rectangles', Counter(row[-1] for row in rows), flush=True)


def check_map(name, source, output):
    cells = defaultdict(set)
    for row in (output/(name+'.surfaces')).read_text().splitlines():
        data = row.split()
        x1, y1, x2, y2, z = map(int, data[:-1])
        if data[-1] not in MATERIALS or x1 >= x2 or y1 >= y2 or z % Z_STEP:
            raise ValueError(f'Invalid {name} surface record')
        for x in range(x1, x2, STEP):
            for y in range(y1, y2, STEP):
                cells[x, y].add(z)

    def covered(x, y, z):
        key = tuple(STEP*((a+STEP//2)//STEP)-STEP//2 for a in (x, y))
        return any(abs(h-z) <= 24 for h in cells.get(key, ()))

    spawns = [list(map(float, line.split()[2:5]))
              for line in (source/'warehouse.txt').read_text().splitlines() if line.startswith('spawn ')]
    if not spawns or not all(covered(*s) for s in spawns):
        raise ValueError(f'Missing spawn surface in {name}')
    nav = np.loadtxt(source/'navigation.txt', usecols=(0, 1, 2), ndmin=2)
    hits = sum(covered(*point) for point in nav)
    print(name, len(spawns), 'spawns covered,', hits, 'of', len(nav), 'navigation points covered')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--content', type=Path, default=Path('work/SuddenAttack2/SA2Game/Content'))
    ap.add_argument('--output', type=Path, default=Path('build/assets'))
    ap.add_argument('--check', action='store_true', help='verify existing samples and coverage')
    ap.add_argument('maps', nargs='*')
    args = ap.parse_args()
    output = args.output/'audio'
    maps = {d.name: d for d in (args.content/'SA-RE/Umap').iterdir()
            if d.is_dir() and d.name not in ('First_5min', 'WaveDefence', 'Lobby')}
    for name in args.maps:
        if name not in maps:
            ap.error(f'Unknown two-team map {name}')
    if args.check:
        check_sounds(output)
    else:
        output.mkdir(parents=True, exist_ok=True)
        sounds(args.content, output)
        lib = Materials(args.content)
    for name in args.maps or sorted(maps):
        source = args.output if name == 'WareHouse' else args.output/'maps'/name
        if args.check:
            check_map(name, source, output)
        else:
            build_map(lib, maps[name], source, output)


if __name__ == '__main__':
    main()
