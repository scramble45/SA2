"""Associate WH02 vertex ranges with original physical material IDs and UV masks."""
import json
from pathlib import Path
import struct
from collections import Counter

import numpy as np
from surfaces import Materials, MATERIALS, pass_for


TYPES = MATERIALS + ('Ice', 'Through')


def build(lib, directory, folder):
    actors = json.loads((folder/'warehouse.json').read_text())['actors']
    overrides = lib.components(directory, {actor['source'] for actor in actors})
    raw = np.memmap(folder/'warehouse.bin', mode='r', dtype='u1')
    masks, rows = {}, []
    counts = Counter()
    for actor in actors:
        key = actor['source'], actor.get('component', actor['actor'])
        for part in actor['sections']:
            layer = part['layer']
            if layer != 1 and not (layer == 2 and pass_for(actor['mesh'], part['material']) == 1):
                continue
            mat = overrides[key] if key in overrides else lib.material(part['material'])
            start, count = part['offset'], part['vertices']
            if not count:
                continue
            assert count % 3 == 0 and start + count * 40 <= len(raw)
            uv = b''
            if isinstance(mat, tuple):
                mask, channel = mat
                name = part['material']
                index = masks.setdefault(name, (len(masks)+1, mask))[0]
                if channel:
                    coords = lib.coordinates(actor['mesh'], channel)[part['slot']]
                else:
                    coords = np.frombuffer(raw, '<f4', count*10, start).reshape(-1,10)[:,6:8]
                assert coords.shape == (count, 2) and np.isfinite(coords).all()
                uv = coords.astype('<f4').tobytes()
                mat = -index
            counts['mask' if mat < 0 else TYPES[mat-1] if mat else 'unknown'] += count//3
            rows.append((start, count, mat, uv))
    rows.sort()
    with (folder/'impacts.bin').open('wb') as out:
        out.write(struct.pack('<4sIII', b'IM01', len(raw), len(masks), len(rows)))
        for _, mask in masks.values():
            out.write(struct.pack('<II', *mask.shape[::-1]))
            out.write(mask.tobytes())
        end = 0
        for start, count, mat, uv in rows:
            assert end <= start
            end = start + count * 40
            out.write(struct.pack('<IIi', start, count, mat))
            out.write(uv)
    print(directory.name, len(rows), len(masks), counts, flush=True)


if __name__ == '__main__':
    root = Path('work/SuddenAttack2/SA2Game/Content')
    lib = Materials(root)
    # ImpactInfo_AR and ImpactInfo_PT alias MMO to Stone. The footstep
    # table leaves ice and non-solid materials unclassified.
    for name, kind in [('fx_ice_penetrate', 'Ice'), ('fx_mmo', 'Stone'),
                       ('fx_through', 'Through'), ('fx_through_penetrate', 'Through')]:
        lib.types['fx_physicsmaterial.' + name] = TYPES.index(kind) + 1
    assets = Path('build/assets')
    for directory in sorted((root/'SA-RE/Umap').iterdir()):
        if directory.is_dir() and directory.name not in ('First_5min', 'WaveDefence', 'Lobby'):
            build(lib, directory, assets if directory.name == 'WareHouse' else assets/'maps'/directory.name)
