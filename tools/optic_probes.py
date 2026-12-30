#!/usr/bin/env python3
"""Export the supplied scene captures for the client weapon optics."""
import argparse
from functools import lru_cache
from pathlib import Path
import re
from struct import Struct

import numpy as np

from level import DEFAULT_MAP, Package
from water import cube, probes

ROOT = Path(__file__).resolve().parents[1]
CONTENT = DEFAULT_MAP.parents[2]
ASSETS = ROOT / 'build/assets'
SIDE = 64
HEADER = Struct('<4sII')
CENTER = Struct('<3f')


def export(folder, output):
    # Different capture actors may share an origin. Keep their package order
    # and all six authored faces for each, including the co-located Mansion pairings.
    captures = list(probes(folder))
    if not captures:
        raise ValueError(f'No optic probes in {folder}')
    package = lru_cache(maxsize=1)(Package)
    output.parent.mkdir(parents=True, exist_ok=True)
    tmp = output.with_suffix('.bin.tmp')
    try:
        with tmp.open('wb') as stream:
            stream.write(HEADER.pack(b'OPC1', len(captures), SIDE))
            for center, (path, index) in captures:
                if center.shape != (3,) or not np.all(np.isfinite(center)):
                    raise ValueError(f'Invalid capture location in {path} export {index}')
                faces = list(cube(package(path), index))
                if len(faces) != 6 or any(len(face) != SIDE * SIDE * 3 for face in faces):
                    raise ValueError(f'Invalid capture size in {path} export {index}')
                stream.write(CENTER.pack(*center))
                stream.writelines(faces)
        tmp.replace(output)
    finally:
        tmp.unlink(missing_ok=True)
    return len(captures)


def build(content=CONTENT, assets=ASSETS):
    catalog = (ROOT / 'server/catalog.hpp').read_text()
    maps = re.findall(r'\{\d+, "([A-Za-z0-9_]+)", "', catalog)
    if len(maps) != 13 or maps[0] != 'WareHouse':
        raise ValueError('Review the updated PvP map catalog')
    total = 0
    for name in maps:
        dest = assets if name == 'WareHouse' else assets / 'maps' / name
        count = export(content / 'SA-RE/Umap' / name, dest / 'optic-probes.bin')
        total += count
        print(name, count, 'optic probes')
    return total


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=CONTENT)
    parser.add_argument('--assets', type=Path, default=ASSETS)
    args = parser.parse_args()
    print(build(args.content, args.assets), 'optic probes in total')
