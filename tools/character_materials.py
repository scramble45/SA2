#!/usr/bin/env python3
"""Recover cutout opacity and face materials beside the existing RGB soldier batches."""
import argparse
from io import BytesIO
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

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


def build(archive, out):
    with models.source(archive) as source, TemporaryDirectory(dir=out) as tmp:
        for key in sidearms.FAMILIES:
            path = sidearms.family_path(key, 'soldier-materials').with_suffix('.bin')
            dest = Path(tmp) / path
            dest.parent.mkdir(exist_ok=True, parents=True)
            dest.write_bytes(convert(source, out, key))
        for f in Path(tmp).rglob('*.bin'):
            f.replace(out / f.relative_to(tmp))


if __name__ == '__main__':
    nested = models.ROOT / 'work/second' / models.ASSETS
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', type=Path, default=nested if nested.is_file()
                        else models.ROOT / 'Sudden Attack 2.zip')
    parser.add_argument('--out', type=Path, default=models.ROOT / 'build/assets')
    args = parser.parse_args()
    build(args.archive, args.out)
