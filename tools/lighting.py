"""Recover the Warehouse actor lightmap bindings and pack an RGB light atlas."""
import json
from functools import lru_cache
from pathlib import Path
from struct import unpack_from

import numpy as np
from PIL import Image

if __package__:
    from .level import DEFAULT_MAP, Package
else:
    from level import DEFAULT_MAP, Package


SIZE = 4096
ART = 'Final_WareHouse_ArtData'


def _pixels(p, index):
    """Read the top mip of a local DXT1 coefficient or G8 distance texture."""
    props, offset = p.properties(index)
    offset += 16 + unpack_from('<I', p.data, offset+8)[0]
    count, flags, _, length, pos = unpack_from('<5I', p.data, offset)
    w, h = props['SizeX'], props['SizeY']
    if (not count or flags or pos != offset+20
            or unpack_from('<2I', p.data, pos+length) != (w, h)):
        raise ValueError(f'Unsupported lightmap storage in export {index}')
    raw = p.data[pos:pos+length]
    if props['Format'] == 'PF_G8' and length == w*h:
        return np.frombuffer(raw, 'u1').reshape(h, w)
    if props['Format'] == 'PF_DXT1' and length == w*h//2:
        return np.asarray(Image.frombytes('RGBA', (w, h), raw, 'bcn', 1).convert('RGB'))
    raise ValueError(f'Unsupported lightmap pixels in export {index}')


def _region(image, scale, bias, border=1):
    # Atlas coordinates refer to the interior, with one padding texel per side.
    height, width = image.shape[:2]
    x, y = round(bias[0]*width)-border, round(bias[1]*height)-border
    w, h = round(scale[0]*width)+2*border, round(scale[1]*height)+2*border
    if min(x, y) < 0 or w != h or x+w > width or y+h > height:
        raise ValueError('Unexpected Warehouse lightmap subregion')
    return image[y:y+h, x:x+w]


def _binding(p, index):
    """Decode the first StaticMeshComponent LOD after its tagged properties."""
    _, pos = p.properties(index)
    lods, shadows = unpack_from('<II', p.data, pos)
    if not lods:
        return None
    pos += 8
    shadow = unpack_from('<i', p.data, pos)[0] if shadows else None
    pos += 4*shadows
    vertices, = unpack_from('<I', p.data, pos)
    pos += 4 + vertices*4
    kind, = unpack_from('<I', p.data, pos)
    if kind != 2:
        return None
    lights, = unpack_from('<I', p.data, pos + 4)
    pos += 8 + 16*lights
    if pos+48 > p.exports[index].offset + p.exports[index].size:
        raise ValueError(f'Truncated lightmap in export {index}')
    color, *a = unpack_from('<i3f', p.data, pos)
    direction, *b = unpack_from('<i3f', p.data, pos+16)
    sx, sy, u, v = unpack_from('<4f', p.data, pos+32)
    if (not p.exports[color].name.startswith('NormalizedAverageColor')
            or not p.exports[direction].name.startswith('DirectionalMaxComponent')):
        raise ValueError(f'Unexpected lightmap texture pair in export {index}')
    return color, direction, a, b, (sx, sy), (u, v), shadow


def _component(p, index):
    component = p.exports[index]
    if component.kind != 'DominantDirectionalLightComponent':
        return p.properties(index)[0]
    # This component serializes a uint16 shadow depth array before the usual header.
    count, = unpack_from('<I', p.data, component.offset)
    return p.tags(component.offset + 12 + 2*count, component.offset + component.size)[0]


def _dominant(directory):
    return dominant_light(Package(directory / 'Final_WareHouse_ArtEnv.umap'))


def dominant_light(env):
    actor = next(i for i, obj in env.exports.items() if obj.kind == 'DominantDirectionalLight')
    props, _ = env.properties(actor)
    d = _component(env, props['LightComponent'])
    color = np.array(d.get('LightColor', (255, 255, 255))[:3][::-1], dtype=np.float32) / 255
    pitch = props.get('Rotation', (-16384, 0, 0))[0] * 2*np.pi / 65536
    return d['LightGuid'], (color**2.2 * d.get('Brightness', 1) * -np.sin(pitch)).astype('f4')


def light_inventory(directory):
    """Export authored light settings, including default values from Engine.u."""
    kinds = {'PointLight', 'SpotLight', 'DirectionalLight', 'DominantDirectionalLight',
             'GeneratedMeshAreaLight', 'HeightFog'}
    for name in ('Final_WareHouse_ArtEnv', ART):
        p = Package(Path(directory) / (name + '.umap'))
        for i, obj in p.exports.items():
            if obj.kind not in kinds:
                continue
            actor, _ = p.properties(i)
            k = actor['Component' if obj.kind == 'HeightFog' else 'LightComponent']
            props = _component(p, k)
            down = obj.kind in ('DirectionalLight', 'DominantDirectionalLight', 'SpotLight')
            record = dict(package=name, export=i, actor=obj.name, kind=obj.kind, component=k,
                          location=actor.get('Location', (0, 0, 0)),
                          rotation=actor.get('Rotation', (-16384 if down else 0, 0, 0)),
                          rgb=props.get('LightColor', (255, 255, 255))[:3][::-1])
            if obj.kind == 'HeightFog':
                record.update(height=props['Height'], density=props['Density'],
                              start_distance=props['StartDistance'])
            else:
                record.update(guid=props['LightGuid'].hex(), brightness=props.get('Brightness', 1),
                              enabled=props.get('bEnabled', True), casts_shadows=props.get('CastShadows', True),
                              built_flag=props.get('bHasLightEverBeenBuiltIntoLightMap'))
                if obj.kind in ('PointLight', 'SpotLight', 'GeneratedMeshAreaLight'):
                    record.update(radius=props.get('Radius', 1024), falloff=props.get('FalloffExponent', 2))
                if obj.kind in ('SpotLight', 'GeneratedMeshAreaLight'):
                    record.update(inner_angle=props.get('InnerConeAngle', 0),
                                  outer_angle=props.get('OuterConeAngle', 44))
            yield record


def _patches(directory):
    p = Package(directory / (ART + '.umap'))
    pixels = lru_cache(maxsize=None)(lambda i: _pixels(p, i))
    guid, sunlight = _dominant(directory)
    linear = (np.arange(256, dtype='f4') / 255)**2.2
    for i, obj in p.exports.items():
        if obj.kind != 'StaticMeshActor':
            continue
        d, _ = p.properties(i)
        info = _binding(p, d['StaticMeshComponent'])
        if not info:
            continue
        yield obj.name, decode_patch(p, pixels, info, (guid, sunlight), linear)


def decode_patch(p, pixels, info, sun, linear, border=1):
    """Decode the first LOD using the map's dominant light when available."""
    color, direction, a, b, scale, bias, shadow = info
    rgb = linear[_region(pixels(color), scale, bias, border)] * np.asarray(a, dtype='f4')
    basis = linear[_region(pixels(direction), scale, bias, border)] * np.asarray(b, dtype='f4')
    # For a flat tangent-space normal all three directional weights are equal.
    rgb *= basis.mean(axis=2, keepdims=True)
    if shadow and sun is not None:
        guid, sunlight = sun
        mask, _ = p.properties(shadow)
        if mask['LightGuid'] != guid or mask['bIsShadowFactorTexture']:
            raise ValueError(f'Unexpected shadow mask {shadow}')
        distance = _region(pixels(mask['Texture']), mask['CoordinateScale'],
                           mask.get('CoordinateBias', (0, 0)), border)
        if distance.shape != rgb.shape[:2]:
            raise ValueError(f'Unmatched shadow resolution in export {shadow}')
        # Approximate the dominant light using the stored signed-distance mask.
        coverage = np.clip((distance.astype('f4') - 120) / 15, 0, 1)
        rgb += sunlight * coverage[:, :, None]
    # The GL combine stage doubles this gamma-space multiplier.
    patch = np.rint(np.minimum(255, 127.5 * (rgb ** (1 / 2.2)))).astype('u1')
    return patch


class LightAtlas:
    """Top-down RGB8 atlas. Sample using the StaticMesh lightmap UV channel."""

    def __init__(self, directory):
        self.pixels = np.full((SIZE, SIZE, 3), 128, dtype='u1')
        self.regions = {}
        x = y = row = 0
        for actor, patch in sorted(_patches(Path(directory)), key=lambda pair: -len(pair[1])):
            n = len(patch)
            if x+n > SIZE:
                y += row
                x = row = 0
            if y+n > SIZE:
                raise ValueError('Light atlas overflow')
            self.pixels[y:y+n, x:x+n] = patch
            self.regions[actor] = (np.array([x+1, y+1], dtype='f4'), n-2)
            x += n
            row = max(n, row)
        if len(self.regions) != 927 or y+row > SIZE-64:
            raise ValueError('Unexpected Warehouse lightmap coverage')

    def uv(self, mesh, light_uv):
        region = self.regions.get(mesh.get('actor')) if mesh.get('source') == ART else None
        if not region:
            return np.full_like(light_uv, (SIZE-32)/SIZE, dtype='f4')
        origin, extent = region
        return (np.clip(light_uv, 0, 1) * extent + origin) / SIZE

    def save(self, output_path):
        path = Path(output_path)
        path.parent.mkdir(parents=True, exist_ok=True)
        self.pixels.tofile(path)


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path, nargs='?', default=DEFAULT_MAP)
    parser.add_argument('--output', type=Path, default=Path('build/assets/light.rgb'))
    parser.add_argument('--inventory', type=Path, help='also write placed lights and fog to JSON')
    args = parser.parse_args()
    atlas = LightAtlas(args.directory)
    atlas.save(args.output)
    print(f'{len(atlas.regions)} actor lightmaps in {args.output}')
    if args.inventory:
        records = list(light_inventory(args.directory))
        args.inventory.parent.mkdir(parents=True, exist_ok=True)
        args.inventory.write_text(json.dumps(records, indent=2) + '\n', encoding='utf-8')
        print(f'{len(records)} light and fog actors in {args.inventory}')
