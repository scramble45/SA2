#!/usr/bin/env python3
"""Recover cutout opacity and face materials beside the existing RGB soldier batches."""
import argparse
from io import BytesIO
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

import numpy as np
from PIL import Image

if __package__:
    from . import models, sidearms
else:
    import models
    import sidearms


def texture_order(source, key):
    stem = 'PC_TP_' + ('Male_' if key.startswith('m') else 'Female_') + key[2:].capitalize()
    base = f'- PC and NPC/Trd person (player characters)/{stem}/{stem}'
    return dict.fromkeys(name for suffix in ('.psk', '_Hair.psk', '_Bag.psk')
                         if base + suffix in source.NameToInfo
                         for name, _ in models.mesh(source, base + suffix))


def convert(source, root, key):
    model = root / sidearms.family_path(key, 'soldier').with_suffix('.bin')
    names = texture_order(source, key)
    result = BytesIO()
    result.write(pack('<4sI', b'MAT1', len(names)))
    masked = 0
    with model.open('rb') as soldier:
        for name in names:
            count, w, h = models.BATCH.unpack(soldier.read(12))
            image = Image.open(BytesIO(source.read(name)))
            if image.size != (w, h) or image.convert('RGB').tobytes() != soldier.read(w*h*3):
                raise ValueError(f'{key} material order differs at {name}')
            soldier.seek(count * 32, 1)
            kind = 0
            if image.mode == 'RGBA':
                kind = 1
            elif name == models.SHARED + 'Eye_D.tga':
                kind = 2
            elif name.lower().endswith('_face_d.tga'):
                kind = 3
            result.write(pack('<4I', count, w, h, kind))
            if kind == 1:
                result.write(image.getchannel('A').tobytes())
                masked += 1
            elif kind in (2, 3):
                # RGB tangent normal and specular strength in alpha. The shader
                # samples them together, using the original diffuse UV set.
                maps = (['Eye_001_N', 'Eye_S_2'] if kind == 2 else
                        [Path(name).stem[:-1] + suffix for suffix in ('N', 'S')])
                layers = [Image.open(BytesIO(source.read(str(Path(name).parent / (n + '.tga')))))
                          for n in maps]
                normal = layers[0].convert('RGB')
                specular = layers[1].convert('L').resize(normal.size, Image.Resampling.BILINEAR)
                normal.putalpha(specular)
                result.write(pack('<2I', *normal.size))
                result.write(normal.tobytes())
    print(key, len(names), 'body batches,', masked, 'opacity maps')
    return result.getvalue()


def strand_tilt(diffuse, size):
    """Estimate the local strand slope from the original colour and cutout gradients."""
    # Fit a local line normal over a 7x7 window. The cards are oriented
    # along V, so flat and isotropic areas can fall back to that direction.
    def average(x):
        for axis in (0, 1):
            padded = np.pad(x, [(4, 3) if i == axis else (0, 0) for i in range(2)], mode='edge')
            sums = np.cumsum(padded, axis=axis)
            x = (sums[7:] - sums[:-7] if axis == 0 else sums[:, 7:] - sums[:, :-7]) / 7
        return x

    y, x = np.gradient(np.asarray(diffuse.convert('L'), float))
    v, u = np.gradient(np.asarray(diffuse.getchannel('A'), float) * .25)
    xx = average(x*x + u*u)
    xy = average(x*y + u*v)
    yy = average(y*y + v*v)
    tilt = -xy / np.maximum(xx + 1, yy)
    encoded = np.rint(127.5 + 127.5 * np.clip(tilt * diffuse.height / diffuse.width, -1, 1))
    return Image.fromarray(encoded.astype('u1')).resize(size, Image.Resampling.BILINEAR)


def hair_materials(source, out):
    # Some teams share textures, and two male styles use a common specular
    # mask. Resolve .mat references rather than assuming file-name suffixes.
    maps = {}
    textures = {}
    for name in source.namelist():
        if name.endswith('.mat') and 'hair' in name.lower():
            fields = dict(line.split('=', 1) for line in source.read(name).decode().splitlines() if '=' in line)
            if 'Diffuse' in fields:
                maps[fields['Diffuse']] = fields
        if name.endswith('.tga'):
            textures.setdefault(Path(name).stem, name)
    for key in sidearms.FAMILIES:
        entries = []
        for index, name in enumerate(texture_order(source, key)):
            if 'hair' not in name.lower():
                continue
            material = maps[Path(name).stem]
            diffuse = Image.open(BytesIO(source.read(name)))
            normal, spec = [Image.open(BytesIO(source.read(textures[material[field]])))
                            for field in ('Normal', 'Specular')]
            spec = spec.convert('L').resize(normal.size, Image.Resampling.BILINEAR)
            packed = Image.merge('RGBA', (normal.getchannel('R'), normal.getchannel('G'),
                                          strand_tilt(diffuse, normal.size), spec))
            entries.append(pack('<3I', index, *normal.size) + packed.tobytes())
        if entries:
            (out / 'hair').mkdir(exist_ok=True)
            (out / 'hair' / (key + '.bin')).write_bytes(pack('<4sI', b'HR01', len(entries)) + b''.join(entries))


def build(archive, out, hair_only=False):
    with models.source(archive) as source, TemporaryDirectory(dir=out) as tmp:
        hair_materials(source, Path(tmp))
        if not hair_only:
            for key in sidearms.FAMILIES:
                path = sidearms.family_path(key, 'soldier-materials').with_suffix('.bin')
                dest = Path(tmp) / path
                dest.parent.mkdir(exist_ok=True, parents=True)
                dest.write_bytes(convert(source, out, key))
        for f in Path(tmp).rglob('*.bin'):
            dest = out / f.relative_to(tmp)
            dest.parent.mkdir(exist_ok=True, parents=True)
            f.replace(dest)


if __name__ == '__main__':
    nested = models.ROOT / 'work/second' / models.ASSETS
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', type=Path, default=nested if nested.is_file()
                        else models.ROOT / 'Sudden Attack 2.zip')
    parser.add_argument('--out', type=Path, default=models.ROOT / 'build/assets')
    parser.add_argument('--hair-only', action='store_true')
    args = parser.parse_args()
    build(args.archive, args.out, args.hair_only)
