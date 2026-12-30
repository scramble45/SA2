#!/usr/bin/env python3
"""Build WH02 level artwork for the other maps in the supplied SA2 client."""
import argparse
from collections import Counter, defaultdict
from functools import lru_cache
import json
from pathlib import Path
import re
import struct
import tempfile

import numpy as np
from PIL import Image

from level import Package, _array, _placement, matrix
from lighting import SIZE, _binding, _pixels, dominant_light, decode_patch
from warehouse import Library, geometry, render_pass


class MapLibrary(Library):
    """Allow local map assets and resolve ambiguous UE3 material names."""

    def __init__(self, content, directory):
        super().__init__(content)
        self.files.update({f.stem.lower(): f for f in directory.glob('*.umap')})
        self.composites = {}

    def pixels(self, name, limit):
        if name in self.composites:
            return self.composites[name]
        try:
            return super().pixels(name, limit)
        except ValueError:
            # A few non-square textures have just one full-sized mip.
            image = super().pixels(name, 4096)
            image.thumbnail((limit, limit), Image.Resampling.LANCZOS)
            return image

    @lru_cache(maxsize=4096)
    def masked(self, name):
        """Material instances usually inherit their blend mode from a shared parent."""
        seen = set()
        while name and name not in seen:
            seen.add(name)
            try:
                pkg, i = self.lookup(name)
                props = pkg.properties(i)[0]
            except (KeyError, ValueError, struct.error):
                break
            if props.get('bIsMasked') or props.get('BlendMode') == 'BLEND_Masked':
                return True
            if not props.get('Parent'):
                break
            name = pkg.path(props['Parent'])
        return False

    def sky(self, p, idx, props):
        """Bake the sky instance's gradient and both cloud masks at time zero."""
        params = {}
        e = p.exports[idx]
        for field in ('VectorParameterValues', 'TextureParameterValues', 'ScalarParameterValues'):
            if field not in props:
                continue
            values = props[field]
            pos = p.data.find(values, e.offset) + 4
            for _ in range(struct.unpack_from('<I', values)[0]):
                v, pos = p.tags(pos, e.offset+e.size)
                params[v['ParameterName']] = v['ParameterValue']
        def color(key):
            return np.array(params[key][:3], dtype='f4')

        w, h = (2048, 1024) if params.get('MoonTexture') else (512, 256)
        m1, m2 = [np.asarray(self.pixels(p.path(params['Cloud_MaskTexture'+k]), 512)
                     .convert('L').resize((w, h)), dtype='f4')/255 for k in ('1', '2')]
        t = np.linspace(0, 1, h, dtype='f4')[:, None, None]
        # Day01 maps each hemisphere from pole (0) to horizon (1).
        middle = color('Middle_Color')
        sky = (middle + (color('Zenith_Color') - middle)*np.maximum(0, 1-2*t)
               + (color('Horizontal_Color') - middle)*np.maximum(0, 2*t-1))
        mask = (1-(1-m1)*(1-m2))[:, :, None]
        if '_Night' in e.name:
            # The bright orange cloud highlight is a daytime contribution. Both
            # night domes have Sun_Scale=0. Shade clouds by moonlight instead.
            moon = color('Moon_Color') if 'Moon_Color' in params else color('Middle_Color')
            moon = moon / max(.01, moon.max())
            horizon = np.maximum(0, 2*t-1)
            sky = sky * (1-horizon) + color('Middle_Color') * horizon
            rgb = sky * (1 - .45*mask) + moon * (.025*mask + .05*mask**3)
            if params.get('MoonTexture'):
                # Project the original sprite onto the dome. Match the angular
                # aspect ratio of the UVs at the moon's elevation.
                img = self.pixels(p.path(params['MoonTexture']), 512)
                cx = .5 + params['MoonPosition_X']
                cy = .5 - params['MoonPosition_Y']
                y, x = np.ogrid[:h, :w]
                u = (x / w - cx) * 2*np.pi * np.sin(cy*np.pi/2)
                v = (y / h - cy) * np.pi/2
                size = .67 * params['Moon_Scale']
                ix, iy = [np.clip(((.5 + q/size)*img.width).astype(int),0,img.width-1)
                          for q in (u,v)]
                pixel = np.asarray(img.rotate(params['Moon_Rotation']), dtype='f4')[iy, ix]/255
                light = pixel[:,:,:3] * pixel[:,:,3:] * params['Moon_Intensity']
                halo = np.exp(-18*(u*u+v*v)/size**2)[:,:,None]
                rgb += moon * (light + halo*.085) * (1-.65*mask)
        else:
            rgb = sky*(1-mask) + mask*color('CloudBrightness_Color')
        return Image.fromarray(np.rint(np.clip(rgb, 0, 1)**(1/2.2)*255).astype('u1')).convert('RGBA')

    @lru_cache(maxsize=2048)
    def texture(self, material):
        if material in self.composites:
            return material
        # A night sky material references the moon as well as the sky gradient.
        # Treating its first texture parameter as diffuse stretches the moon over the dome.
        if material.startswith('COM_Nature_SkyA.') and '_Night' in material:
            p, i = self.lookup(material)
            self.composites[material] = self.sky(p, i, p.properties(i)[0])
            return material
        tex = self.diffuse(material)
        if tex or not material:
            return tex
        try:
            p, idx = self.lookup(material)
            if p.exports[idx].kind == 'Texture2D':
                return material
            if material.startswith('COM_Nature_Sky'):
                self.composites[material] = self.sky(p, idx, p.properties(idx)[0])
                return material
            # Some packages assign the same object name to both a MaterialInstance
            # and StaticMesh. Restrict fallback candidates to the same asset stem.
            stem = re.sub(r'_(?:sm|mit|mat)\d+$', '', p.exports[idx].name, flags=re.I)
            for i, obj in p.exports.items():
                if obj.kind == 'Texture2D' and obj.name.lower().startswith(stem.lower()+'_d'):
                    return p.path(i)
            for i, obj in p.exports.items():
                if obj.outer == idx and obj.kind.startswith('MaterialExpressionTextureSample'):
                    ref = p.properties(i)[0].get('Texture')
                    if ref:
                        return p.path(ref)
        except (KeyError, ValueError, struct.error):
            pass
        return ''


def terrain_texture(lib, p, index):
    """Composite MGarden's three painted TerrainMaterial layers once."""
    d, pos = p.properties(index)
    if (d['SizeX'], d['SizeY'], d['Format']) != (65, 65, 'PF_A8R8G8B8'):
        raise ValueError('Unexpected MGarden terrain weight map')
    # The first three TerrainMaterial weights are stored B, G, R in this build.
    w = np.frombuffer(p.data, 'u1', 65*65*4, pos+36).reshape(65, 65, 4)[:, :, :3]
    if not (w.sum(axis=2) == 255).all():
        raise ValueError('MGarden terrain weights do not sum to one')
    n = 2048
    weights = np.asarray(Image.fromarray(w).resize((n, n), Image.Resampling.BILINEAR,
                                                   box=(.5, .5, 64.5, 64.5)))
    rgb = np.zeros((n, n, 3), dtype='f4')
    xy = (np.arange(n, dtype='f4')+.5)*(64/n)
    x = xy[None, :]
    for channel, layer in enumerate(('GnGrass02', 'GnGrass01', 'WetSoil01')):
        mat, i = lib.lookup(f'Terrain_Material.MG_Terrain_GroundA_{layer}_TM01')
        props = mat.properties(i)[0]
        tex = lib.texture(mat.path(props['Material']))
        image = np.asarray(lib.pixels(tex, 128).convert('RGB'))
        # Serialized FMatrix planes are WXYZ. Apply the stored UV affine map.
        m = np.array(props['LocalToMapping'], dtype='f4').reshape(4, 4)[:, 1:3]
        for start in range(0, n, 128):
            rows = slice(start, start+128)
            y = xy[rows, None]
            u, v = [m[0,j]*x + m[1,j]*y + m[3,j] for j in range(2)]
            xx = np.floor(u*image.shape[1]).astype(int) % image.shape[1]
            yy = np.floor(v*image.shape[0]).astype(int) % image.shape[0]
            rgb[rows] += image[yy, xx] * (weights[rows, :, channel, None].astype('f4')/255)
    return Image.fromarray(np.clip(rgb, 0, 255).astype('u1')).convert('RGBA')


def terrain(lib, p, i, pixels, sun, linear, actors, patches, meshes):
    """Use the full-resolution TerrainComponent positions and their own bakes."""
    d = p.properties(i)[0]
    if (d['NumPatchesX'], d['NumPatchesY'], d['MaxTesselationLevel']) != (64, 64, 8):
        raise ValueError('Unexpected terrain layout')
    w = next(j for j, e in p.exports.items() if e.kind == 'TerrainWeightMapTexture')
    material = p.path(w)
    lib.composites[material] = terrain_texture(lib, p, w)
    grid = np.indices((9, 9), dtype='f4')[::-1].transpose(1, 2, 0)
    corners = np.arange(81).reshape(9, 9)[:-1, :-1].reshape(-1, 1)
    indices = (corners + [0, 1, 10, 0, 10, 9]).ravel()
    for idx, in _array(d['TerrainComponents'], 'i'):
        e = p.exports[idx]
        c, pos = p.properties(idx)
        if struct.unpack_from('<I', p.data, pos)[0] != 81:
            raise ValueError('Unexpected terrain vertex count')
        key = (p.stem, idx)
        a = struct.unpack_from('<i3fi7f', p.data, e.offset+e.size-48)
        shadow = next((j for j, in _array(c['ShadowMaps'], 'i')), None) if c.get('ShadowMaps') else None
        info = a[0], a[4], a[1:4], a[5:8], a[8:10], a[10:12], shadow
        patch = decode_patch(p, pixels, info, sun, linear, border=0)
        patches[key] = np.pad(patch, ((1, 1), (1, 1), (0, 0)), mode='edge')
        v = np.empty((9, 9, 10), dtype='<f4')
        v[:, :, :3] = np.frombuffer(p.data, '<f4', 243, pos+4).reshape(9, 9, 3)
        dy, dx = np.gradient(v[:, :, :3], axis=(0, 1))
        v[:, :, 3:6] = np.cross(dx, dy)
        base = (c.get('SectionBaseX', 0), c.get('SectionBaseY', 0))
        v[:, :, 6:8] = (grid + base)/64
        # Each component includes a one-cell overlap on all four sides.
        v[:, :, 8:10] = ((grid+1)*d['StaticLightingResolution']+.5)/len(patch)
        ref = p.path(idx)
        meshes[ref] = [(material, 0, v.reshape(81, 10)[indices])]
        actors.append((key, p.exports[i].name, ref, [], np.eye(3, 4)))


def atlas(patches, output):
    """Pack square lightmap regions. Reduce the largest tiles only as needed."""
    tiles = sorted(patches.items(), key=lambda item: -len(item[1]))
    shrunk = 0
    while True:
        x = y = height = 0
        positions = {}
        for key, image in tiles:
            n = len(image)
            if x+n > SIZE:
                y += height
                x = height = 0
            if y+n > SIZE-32:
                break
            positions[key] = (x, y)
            x += n
            height = max(height, n)
        else:
            break
        # Keep small prop bakes intact, halving one large bake reduces its
        # footprint by 75 percent. Preserve one pixel of atlas guard space.
        key, image = tiles[0]
        n = len(image)//2
        if n < 4:
            raise ValueError('Map lighting does not fit the WH02 atlas')
        resized = Image.fromarray(image[1:-1, 1:-1]).resize((n-2, n-2), Image.Resampling.BOX)
        tiles[0] = key, np.pad(np.asarray(resized), ((1, 1), (1, 1), (0, 0)), mode='edge')
        tiles.sort(key=lambda item: -len(item[1]))
        shrunk += 1
    pixels = np.full((SIZE, SIZE, 3), 128, dtype='u1')
    uv = {}
    for key, image in tiles:
        x, y = positions[key]
        n = len(image)
        pixels[y:y+n, x:x+n] = image
        uv[key] = (np.array((x+1, y+1), dtype='f4')/SIZE, (n-2)/SIZE)
    pixels.tofile(output)
    return uv, shrunk


def placements(directory, stats, lib, meshes):
    """Read all component-backed world meshes in their authored initial pose."""
    sun = None
    for f in directory.glob('*_ArtEnv.umap'):
        try:
            sun = dominant_light(Package(f))
        except StopIteration:
            pass
    linear = (np.arange(256, dtype='f4')/255)**2.2
    patches = {}
    actors = []
    for f in sorted(directory.glob('*.umap')):
        if f.stem.lower().endswith(('_clan', '_ob', '_snd')):
            continue
        p = Package(f)
        pixels = lru_cache(maxsize=64)(lambda idx: _pixels(p, idx))
        for i, obj in p.exports.items():
            if obj.kind == 'Terrain':
                terrain(lib, p, i, pixels, sun, linear, actors, patches, meshes)
                continue
            if obj.kind not in ('StaticMeshComponent', 'InstancedStaticMeshComponent',
                                'InteractiveFoliageComponent') or obj.outer <= 0:
                continue
            owner = p.exports[obj.outer]
            if owner.kind == 'CameraActor':
                continue
            comp, pos = p.properties(i)
            if not comp.get('StaticMesh'):
                continue
            actor = p.properties(obj.outer)[0]
            if actor.get('bHidden') or comp.get('HiddenGame'):
                stats['hidden components'] += 1
                continue
            path = p.path(comp['StaticMesh'])
            overrides = [p.path(j) for j, in _array(comp['Materials'], 'i')] if comp.get('Materials') else []
            key = (f.stem, i)
            if obj.kind == 'InstancedStaticMeshComponent':
                count, = struct.unpack_from('<I', p.data, pos+4)
                start = obj.offset + obj.size - count*80
                if struct.unpack_from('<II', p.data, start-8) != (80, count):
                    raise ValueError('Unexpected instanced component layout')
                for k in range(count):
                    m = np.frombuffer(p.data, '<f4', 16, start+k*80).reshape(4,4).T
                    actors.append((key, owner.name, path, overrides, m[:3].astype(float)))
                continue
            m = np.array(matrix(_placement(owner, actor)))
            if any(k in comp for k in ('Scale', 'Scale3D', 'Rotation', 'Translation')):
                local = dict(location=comp.get('Translation', (0, 0, 0)),
                             rotation=comp.get('Rotation', (0, 0, 0)), pre_pivot=(0, 0, 0),
                             scale=np.array(comp.get('Scale3D', (1, 1, 1)))*comp.get('Scale', 1))
                m = m @ np.vstack((matrix(local), (0, 0, 0, 1)))
            actors.append((key, owner.name, path, overrides, m))
            if obj.kind == 'StaticMeshComponent':
                info = _binding(p, i)
                if info:
                    # A mesh may have several point/spot shadow textures before
                    # its directional light. Match the authored light by GUID.
                    if sun is not None and info[-1]:
                        count, = struct.unpack_from('<I', p.data, pos+4)
                        shadows = struct.unpack_from(f'<{count}i', p.data, pos+8)
                        match = next((idx for idx in shadows if
                                      p.properties(idx)[0]['LightGuid'] == sun[0]), None)
                        info = (*info[:-1], match)
                    try:
                        patch = decode_patch(p, pixels, info, sun, linear)
                    except (ValueError, KeyError):
                        patch = decode_patch(p, pixels, info, None, linear)
                        stats['shadow mask omitted'] += 1
                    patches[key] = patch
        pixels.cache_clear()
    return actors, patches


def pass_for(mesh, material):
    if re.search(r'(skydome|skydoom|skysphere|nature_sky)', mesh, re.I):
        return 0
    if re.search(r'(grass|decal|leaf|leaves|foliage|(?<!s)tree|bush)', mesh, re.I):
        return 2
    if re.search(r'(lightshaft|lightbeam|tracer|fog[0-9vy]|lensflare)', mesh+' '+material, re.I):
        return 3
    return render_pass(mesh)


def track(pkg, index, name):
    data = pkg.properties(index)[0][name]
    start = pkg.data.index(data, pkg.exports[index].offset)
    tags, end = pkg.tags(start, start + len(data))
    points = tags['Points']
    offset = pkg.data.index(points, start, end) + 4
    rows = []
    for _ in range(struct.unpack_from('<I', points)[0]):
        row, offset = pkg.tags(offset, end)
        rows.append(row)
    return rows


def helicopter(directory, output):
    """Export the relative Matinee transform keys and both independent rotor axes."""
    pkg = Package(directory / 'Final_Salvatore_ArtData3.umap')
    parts = {}
    for i in range(46, 54):
        actor = pkg.properties(i)[0]
        component = actor['StaticMeshComponent']
        parts[pkg.stem, component] = 4 if i <= 51 else i - 47
    body = pkg.properties(51)[0]
    with (output / 'flight.txt').open('w') as stream:
        print(*body['Location'], body['Rotation'][1] * 360 / 65536, file=stream)
        for actor, index, axis in [(52, 71, 2), (53, 75, 0)]:
            props = pkg.properties(actor)[0]
            m = np.array(matrix(_placement(pkg.exports[actor], props)))
            direction = m[:, axis] / np.linalg.norm(m[:, axis])
            first, last = track(pkg, index, 'FloatTrack')
            rate = (last['OutVal']-first['OutVal']) / (last['InVal']-first['InVal'])
            print(*props['Location'], *direction, rate, file=stream)
        for pos, rot in zip(track(pkg, 64, 'PosTrack'), track(pkg, 64, 'EulerTrack'), strict=True):
            if pos['InVal'] != rot['InVal']:
                raise ValueError('Unpaired flight keys')
            print(pos['InVal'], *(v for k in ('OutVal','LeaveTangent','ArriveTangent')
                                  for row in (pos, rot) for v in row[k]), file=stream)
    return parts


def write_map(content, directory, output, limit):
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as temporary:
        staging = Path(temporary)
        build_map(content, directory, staging, limit)
        if (staging / 'flight.txt').exists():
            (staging / 'flight.txt').replace(output / 'flight.txt')
        for name in ('light.rgb', 'warehouse.bin', 'warehouse.json'):
            (staging/name).replace(output/name)


def build_map(content, directory, output, limit):
    dynamic = helicopter(directory, output) if directory.name == 'Salvatore' else {}
    stats = Counter()
    lib = MapLibrary(content, directory)
    meshes = {}
    actors, patches = placements(directory, stats, lib, meshes)
    regions, shrunk = atlas(patches, output/'light.rgb')
    stats['lightmaps'] = len(patches)
    stats['resized'] = shrunk
    del patches
    batches = defaultdict(list)
    untextured = Counter()
    audit = []
    missing = Counter()
    for key, actor, ref, overrides, m in sorted(actors, key=lambda a: a[2]):
        if ref not in meshes:
            meshes[ref] = geometry(*lib.lookup(ref))
        stats['actors'] += 1
        entry = dict(source=key[0], component=key[1], actor=actor, mesh=ref, matrix=m.tolist(),
                     lightmap=key in regions, sections=[])
        audit.append(entry)
        for material, slot, verts in meshes[ref]:
            if slot < len(overrides) and overrides[slot]:
                material = overrides[slot]
            if directory.name == 'Salvatore' and '_NightRow_' in material:
                # The outer dome is a lower detail alternative, not a second opaque sky.
                continue
            tex = lib.texture(material)
            if not tex:
                untextured[material or ref] += 1
            layer = pass_for(ref, material)
            if layer == 1 and lib.masked(material):
                layer = 2
            if key in dynamic:
                layer = dynamic[key]
            section = dict(material=material, slot=slot, texture=tex, layer=layer, vertices=len(verts))
            entry['sections'].append(section)
            batches[layer, tex].append((section, verts, m, key))

    with (output/'warehouse.bin').open('wb') as stream:
        stream.write(b'WH02')
        for (layer, tex), parts in sorted(batches.items()):
            try:
                image = lib.pixels(tex, limit)
            except (ValueError, KeyError, struct.error):
                missing[tex] += len(parts)
                image = Image.new('RGBA', (1, 1), (128, 128, 128, 255))
            stats['texture batches'] += 1
            count = sum(len(v) for _,v,_,_ in parts)
            if count > 2000000:
                raise ValueError(f'Batch over vertex limit: {tex}, {count}')
            stream.write(struct.pack('<4I', layer, count, *image.size))
            stream.write(image.tobytes())
            for section, verts, m, key in parts:
                v = verts.copy()
                v[:, :3] = v[:, :3] @ m[:, :3].T + m[:, 3]
                normals = v[:, 3:6] @ np.linalg.pinv(m[:, :3])
                v[:, 3:6] = normals/np.maximum(.001, np.linalg.norm(normals, axis=1)[:, None])
                if key in regions:
                    offset, scale = regions[key]
                    v[:, 8:10] = np.clip(v[:, 8:10], 0, 1)*scale + offset
                else:
                    v[:, 8:10] = (SIZE-16)/SIZE
                section['offset'] = stream.tell()
                stream.write(v.tobytes())
                stats['triangles'] += len(v)//3
    stats['untextured sections'] = sum(missing.values())
    (output/'warehouse.json').write_text(json.dumps(dict(counts=stats, actors=audit,
        untextured=untextured, missing_pixels=missing), separators=(',', ':')), encoding='utf8')
    print(directory.name, dict(stats), flush=True)
    lib.package.cache_clear()
    lib.texture.cache_clear()
    lib.diffuse.cache_clear()


def check_map(output):
    """Check the exported WH02 stream and its placement report in bounded memory."""
    report = json.loads((output/'warehouse.json').read_text(encoding='utf8'))
    sections = {s['offset']: s['vertices'] for a in report['actors'] for s in a['sections']}
    if (output/'light.rgb').stat().st_size != SIZE*SIZE*3:
        raise ValueError('Incorrect light atlas size')
    batches = triangles = 0
    with (output/'warehouse.bin').open('rb') as f:
        if f.read(4) != b'WH02':
            raise ValueError('Incorrect map header')
        while header := f.read(16):
            layer, count, w, h = struct.unpack('<4I', header)
            if (layer > (6 if (output / "flight.txt").exists() else 3) or not 0 < count <= 2000000 or count % 3
                    or not 0 < min(w, h) <= max(w, h) <= 4096):
                raise ValueError('Invalid draw batch')
            f.seek(w*h*4, 1)
            pos, length = f.tell(), 0
            while length < count:
                n = sections.pop(pos+40*length, 0)
                if n <= 0 or n % 3 or length+n > count:
                    raise ValueError(f'Invalid section at byte {pos+40*length}')
                length += n
            for start in range(0, count, 65536):
                n = min(count-start, 65536)
                v = np.fromfile(f, '<f4', 10*n).reshape(n, 10)
                if not np.isfinite(v).all() or v[:, 8:].min() < 0 or v[:, 8:].max() > 1:
                    raise ValueError(f'Invalid vertex stream at byte {pos}')
            batches += 1
            triangles += count//3
    counts = report['counts']
    if sections or triangles != counts['triangles'] or batches != counts['texture batches']:
        raise ValueError('Placement report disagrees with map')
    print(output.name, batches, 'batches,', triangles, 'triangles verified')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('maps', nargs='*', help='map directory names, default all except WareHouse')
    parser.add_argument('--content', type=Path, default=Path('work/SuddenAttack2/SA2Game/Content'))
    parser.add_argument('--output', type=Path, default=Path('build/assets/maps'))
    parser.add_argument('--size', type=int, default=512)
    parser.add_argument('--check', action='store_true', help='check existing exports without rebuilding')
    args = parser.parse_args()
    if not 4 <= args.size <= 4096:
        parser.error('Choose a maximum texture dimension from 4 to 4096')
    maps = {d.name: d for d in (args.content/'SA-RE/Umap').iterdir() if d.is_dir() and d.name != 'WareHouse'}
    for name in args.maps or sorted(maps):
        if name not in maps:
            parser.error(f'Unknown map {name}')
        if args.check:
            check_map(args.output/name)
        else:
            write_map(args.content, maps[name], args.output/name, args.size)


if __name__ == '__main__':
    main()
