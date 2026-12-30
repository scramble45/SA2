"""Build local, textured triangle batches from the supplied Warehouse UE3 packages."""
from collections import Counter, defaultdict
from functools import lru_cache
from pathlib import Path
import argparse
import re
import struct
from struct import unpack_from

import numpy as np
from PIL import Image

from level import Package, read_level, matrix


# The first position stream follows an array of FStaticMeshElement records.
# Reject false matches in editor bulk data using the UV and index buffer layouts.
POSITIONS = re.compile(rb'\x0c\0\0\0(.{4})\x0c\0\0\0\1', re.S)


def geometry(p, index):
    e = p.exports[index]
    _, start = p.properties(index)
    data = memoryview(p.data)[start:e.offset + e.size]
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
        v = np.empty((n, 8), dtype='<f4')
        v[:, :3] = np.frombuffer(data, '<f4', n*3, j+16).reshape(n, 3)
        v[:, 3:6] = (np.ndarray((n, 3), 'u1', data, t+28, (stride, 1)).astype(float)-127.5) / 127.5
        v[:, 6:] = np.ndarray((n, 2), '<f4' if full else '<f2', data, t+32, (stride, 4 if full else 2))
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
                    score = (5 if name == 'diffusetexture' else 4 if 'diffuse' in name else
                             3 if 'albedo' in name or 'basecolor' in name else
                             2 if re.search(r'_d\d*$', path.lower()) else 0)
                    if score > best[0]:
                        best = score, path
            if best[0]:
                return best[1]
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
                return Image.frombytes('RGBA', (w, h), p.data[t:t+size], 'bcn', codec).convert('RGB')
            t += size + 8
        raise ValueError('no supported texture mip')


def build(root, out, limit):
    lib = Library(root)
    level = read_level(root / 'SA-RE/Umap/WareHouse')
    batches = defaultdict(list)
    count = Counter()
    records = {}
    for m in sorted(level['meshes'], key=lambda m: m['mesh']):
        ref = m['mesh']
        if ref.startswith(('COM_Light_Lightbeam', 'COM_Decal', 'Env_FX_', 'COM_Nature_Grass', 'COM_Nature_Sky')):
            continue  # Translucent effects, projected decals and sky use separate UE3 passes.
        if ref not in records:
            try:
                records[ref] = geometry(*lib.lookup(ref))
            except (ValueError, KeyError, struct.error) as exc:
                print('Skipping', ref, exc)
                records[ref] = []
        if not records[ref]:
            count['unsupported'] += 1
            continue
        count['actors'] += 1
        a = np.array(matrix(m))
        for material, slot, verts in records[ref]:
            if slot < len(m['materials']) and m['materials'][slot]:
                material = m['materials'][slot]
            texture = lib.diffuse(material)
            v = verts.copy()
            v[:, :3] = v[:, :3] @ a[:, :3].T + a[:, 3]
            normals = v[:, 3:6] @ np.linalg.pinv(a[:, :3])
            v[:, 3:6] = normals / np.maximum(0.001, np.linalg.norm(normals, axis=1)[:, None])
            batches[texture].append(v)
    if count['actors'] < 700:
        raise ValueError(f'Insufficient map coverage: {count}')
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open('wb') as f:
        for tex, parts in sorted(batches.items()):
            vertices = np.concatenate(parts)
            count['triangles'] += len(vertices) // 3
            try:
                img = lib.pixels(tex, limit)
                count['diffuse maps'] += 1
                count['textured triangles'] += len(vertices) // 3
            except (ValueError, KeyError, struct.error) as exc:
                if tex:
                    print('Missing texture', tex, exc)
                img = Image.new('RGB', (1, 1), (118, 115, 108))
            f.write(struct.pack('<III', len(vertices), *img.size))
            f.write(img.tobytes())
            f.write(vertices.tobytes())
    print(out, dict(count))


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--content', type=Path, default=Path('work/SuddenAttack2/SA2Game/Content'))
    ap.add_argument('--output', type=Path, default=Path('build/assets/warehouse.bin'))
    ap.add_argument('--size', type=int, default=1024)
    args = ap.parse_args()
    build(args.content, args.output, args.size)
