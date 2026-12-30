"""Build local, textured triangle batches from the supplied Warehouse UE3 packages."""
from collections import Counter, defaultdict
from functools import lru_cache
from pathlib import Path
import argparse
import json
import re
import struct
from struct import unpack_from

import numpy as np
from PIL import Image

if __package__:
    from .level import Package, read_level, matrix, _placement
else:
    from level import Package, read_level, matrix, _placement


# The first position stream follows an array of FStaticMeshElement records.
# Reject false matches in editor bulk data using the UV and index buffer layouts.
POSITIONS = re.compile(rb'\x0c\0\0\0(.{4})\x0c\0\0\0\1', re.S)


def geometry(p, index):
    e = p.exports[index]
    props, start = p.properties(index)
    data = memoryview(p.data)[start:e.offset + e.size]
    if e.kind == 'SkeletalMesh' and e.name == 'COM_Deco_ClothA_WindCloth_SK02':
        # The two suspended cloth actors use the reference skinned mesh in revision 100701.
        # Their packaged rigid stream has stride 61, the render buffer has stride 36.
        if (unpack_from('<II', data, 198) != (2, 1056)
                or unpack_from('<II', data, 49687) != (36, 727)):
            raise ValueError('Cloth LOD does not match revision 100701')
        idx = np.frombuffer(data, '<u2', 1056, 206)
        v = np.zeros((727, 10), '<f4')
        v[:, :3] = np.ndarray((727, 3), '<f4', data, 49695+16, (36, 4))
        v[:, 3:6] = (np.ndarray((727, 3), 'u1', data, 49695+4, (36, 1)).astype(float)-127.5) / 127.5
        v[:, 6:8] = np.ndarray((727, 2), '<f2', data, 49695+28, (36, 2))
        return [(p.path(unpack_from('<i', data, 32)[0]), 0, v[idx])]
    for match in POSITIONS.finditer(data):
        j = match.start()
        n, = unpack_from('<I', match[1])
        t = j + 16 + n * 12
        if not 0 < n <= 65536 or t+24 >= len(data):
            continue
        nuv, stride, count, full, size, length = unpack_from('<6I', data, t)
        if not (count == length == n and size == stride == 8 + nuv*(8 if full else 4) and 1 <= nuv <= 8):
            continue
        u = t + 24 + n * stride
        color, colors = unpack_from('<2I', data, u)
        u += 8
        if colors:
            u += 8 + color * colors
        check, size, count = unpack_from('<3I', data, u)
        if check != n or size != 2 or count % 3 or count*2 > len(data)-u-12:
            continue
        idx = np.frombuffer(data, '<u2', count, u+12)
        if not len(idx) or idx.max() >= n:
            continue
        v = np.empty((n, 10), dtype='<f4')
        v[:, :3] = np.frombuffer(data, '<f4', n*3, j+16).reshape(n, 3)
        v[:, 3:6] = (np.ndarray((n, 3), 'u1', data, t+28, (stride, 1)).astype(float)-127.5) / 127.5
        for dest, channel in [(6, 0), (8, props.get('LightMapCoordinateIndex', 0))]:
            unit = 4 if full else 2
            off = t + 32 + (channel if 0 <= channel < nuv else 0) * 2 * unit
            v[:, dest:dest+2] = np.ndarray((n, 2), '<f4' if full else '<f2', data, off, (stride, unit))
        if not np.isfinite(v).all():
            continue
        parts = []
        while j >= 49:
            j -= 49
            ref, _, _, _, first, tris, _, _, slot, ranges, _, _ = unpack_from('<i11I', data, j)
            if ranges != 1 or first + tris*3 > count or slot > 128:
                break
            parts.append((p.path(ref), slot, v[idx[first:first+tris*3]]))
            if slot == 0:
                break
        if sum(len(section) for _, _, section in parts) == count:
            return parts
    raise ValueError('unsupported LOD layout')


class Library:
    def __init__(self, root):
        self.files = {f.stem.lower(): f for f in root.rglob('*.upk')}

    @lru_cache(maxsize=4)
    def package(self, stem):
        p = Package(self.files[stem])
        return p, {p.path(i).lower(): i for i in p.exports}

    def lookup(self, name):
        p, lookup = self.package(name.split('.')[0].lower())
        return p, lookup[name.lower()]

    @lru_cache(maxsize=None)
    def diffuse(self, material):
        if not material:
            return ''
        try:
            p, i = self.lookup(material)
            d, _ = p.properties(i)
            tex = d.get('TextureParameterValues', b'')
            best = (0, '')
            # TextureParameterValue is a tagged UE3 struct per parameter.
            if tex:
                pos = p.data.find(tex, p.exports[i].offset) + 4
                for _ in range(unpack_from('<I', tex)[0]):
                    prop, pos = p.tags(pos, p.exports[i].offset + p.exports[i].size)
                    ref = prop.get('ParameterValue')
                    if not ref:
                        continue
                    name = prop.get('ParameterName', '').lower()
                    path = p.path(ref)
                    score = (6 if name == 'lightbeamtexture1' else 5 if name == 'diffusetexture' else 4 if 'diffuse' in name else
                             3 if 'albedo' in name or 'basecolor' in name else
                             2 if re.search(r'_d\d*$', path.lower()) else 0)
                    if score > best[0]:
                        best = score, path
            if best[0]:
                return best[1]
            # Base materials reference their samples via nested expression exports.
            samples = []
            for j, e in p.exports.items():
                if e.outer == i and e.kind.startswith('MaterialExpressionTextureSample'):
                    sample, _ = p.properties(j)
                    if sample.get('Texture'):
                        samples.append(p.path(sample['Texture']))
            for suffix in (r'_d[0-9]*$', r'_e[0-9]*$', 'emissive'):
                for path in samples:
                    if re.search(suffix, path.lower()):
                        return path
            # A few simple props have one diffuse texture and no instance override.
            candidates = [p.path(k) for k, v in p.exports.items() if v.kind == 'Texture2D'
                          and re.search(r'_d\d*$', v.name.lower())]
            if len(candidates) == 1:
                return candidates[0]
        except (KeyError, ValueError, struct.error):
            pass
        return ''

    def pixels(self, name, limit):
        p, i = self.lookup(name)
        props, t = p.properties(i)
        fmt = props.get('Format')
        codec = {'PF_DXT1': 1, 'PF_DXT3': 2, 'PF_DXT5': 3}[fmt]
        # Skip optional source art, then choose the best stored mip within budget.
        t += 16 + unpack_from('<I', p.data, t+8)[0]
        mips, = unpack_from('<I', p.data, t)
        t += 4
        for _ in range(min(20, mips)):
            flags, _, size, _ = unpack_from('<4I', p.data, t)
            t += 16
            w, h = unpack_from('<2I', p.data, t+size)
            if flags == 0 and 4 <= min(w, h) and max(w, h) <= limit:
                return Image.frombytes('RGBA', (w, h), p.data[t:t+size], 'bcn', codec)
            t += size + 8
        raise ValueError('no supported texture mip')


def cloth_actors(directory):
    source = directory / 'Final_WareHouse_ArtData.umap'
    p = Package(source)
    for i, e in p.exports.items():
        if e.kind == 'SkeletalMeshActor':
            d, _ = p.properties(i)
            c, _ = p.properties(d['SkeletalMeshComponent'])
            yield dict(_placement(e, d), mesh=p.path(c['SkeletalMesh']), source=source.stem, materials=[])


def render_pass(ref):
    if ref.startswith('COM_Nature_Sky'):
        return 0
    if ref.startswith(('COM_Decal', 'COM_Nature_Grass')):
        return 2
    if ref.startswith(('COM_Light_Lightbeam', 'Env_FX_')):
        return 3
    return 1


def build(root, out, limit):
    lib = Library(root)
    directory = root / 'SA-RE/Umap/WareHouse'
    level = read_level(directory)
    batches = defaultdict(list)
    count = Counter()
    records = {}
    audit = []
    out.parent.mkdir(parents=True, exist_ok=True)
    from lighting import LightAtlas
    lights = LightAtlas(directory)
    placements = level['meshes'] + list(cloth_actors(directory))
    for m in sorted(placements, key=lambda m: m['mesh']):
        ref = m['mesh']
        layer = render_pass(ref)
        if ref not in records:
            records[ref] = geometry(*lib.lookup(ref))
        count['actors'] += 1
        a = np.array(matrix(m))
        entry = dict(m, matrix=a.tolist(), sections=[])
        for material, slot, verts in records[ref]:
            if slot < len(m['materials']) and m['materials'][slot]:
                material = m['materials'][slot]
            texture = lib.diffuse(material)
            if not texture:
                raise ValueError(f'No diffuse or effect texture for {material} in {ref}')
            v = verts.copy()
            v[:, :3] = v[:, :3] @ a[:, :3].T + a[:, 3]
            normals = v[:, 3:6] @ np.linalg.pinv(a[:, :3])
            v[:, 3:6] = normals / np.maximum(0.001, np.linalg.norm(normals, axis=1)[:, None])
            v[:, 8:10] = lights.uv(m, v[:, 8:10])
            section = dict(material=material, texture=texture, slot=slot, layer=layer, vertices=len(v))
            batches[(layer, texture)].append((section, v))
            entry['sections'].append(section)
        audit.append(entry)
    if count['actors'] != 957:
        raise ValueError(f'Incomplete map coverage: {count}')
    lights.save(out.with_name('light.rgb'))
    with out.open('wb') as f:
        f.write(b'WH02')
        for (layer, tex), parts in sorted(batches.items()):
            n = sum(len(v) for _, v in parts)
            count['triangles'] += n // 3
            img = lib.pixels(tex, limit)
            count['texture batches'] += 1
            f.write(struct.pack('<4I', layer, n, *img.size))
            f.write(img.tobytes())
            for section, v in parts:
                section['offset'] = f.tell()
                f.write(v.tobytes())
    out.with_suffix('.json').write_text(json.dumps(dict(actors=audit, starts=level['spawns']), indent=1))
    print(out, dict(count))


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--content', type=Path, default=Path('work/SuddenAttack2/SA2Game/Content'))
    ap.add_argument('--output', type=Path, default=Path('build/assets/warehouse.bin'))
    ap.add_argument('--size', type=int, default=1024)
    args = ap.parse_args()
    build(args.content, args.output, args.size)
