"""Resolve uniform shoot-through materials onto the existing server collision hulls."""
from collections import defaultdict, Counter
from functools import lru_cache
from pathlib import Path

import level
from map_collision import CONTENT, slabs
from surfaces import Materials
from warehouse import geometry


class Cover(Materials):
    def __init__(self, content):
        super().__init__(content)
        p, _ = self.package('fx_physicsmaterial')
        self.types.clear()
        for i, e in p.exports.items():
            if e.kind != 'PhysicalMaterial':
                continue
            prop = p.properties(i)[0]['PhysicalMaterialProperty']
            d = p.properties(prop)[0]
            if d.get('CanShootThrough') and not d.get('Transparency'):
                self.types[p.path(i).lower()] = int(d['MaxShootThroughThickness'])

    @lru_cache(maxsize=None)
    def slots(self, name):
        return [(mat, slot) for mat, slot, verts in geometry(*self.lookup(name)) if len(verts)]

    def thickness(self, mesh):
        if 'physical' in mesh:
            return self.types.get(mesh['physical'].lower(), 0)
        overrides = mesh['materials']
        limits = set()
        for mat, slot in self.slots(mesh['mesh']):
            if slot < len(overrides) and overrides[slot]:
                mat = overrides[slot]
            limit = self.material(mat)
            if not isinstance(limit, int) or not limit:
                return 0
            limits.add(limit)
        return limits.pop() if len(limits) == 1 else 0


def export(lib, directory, folder):
    data = level.read_level(directory)
    for path in directory.glob('*.umap'):
        lib.files[path.stem.lower()] = path
    boxes = [tuple(map(float, row.split()[1:])) for row in (folder/'warehouse.txt').read_text().splitlines()
             if row.startswith('box ')]
    owners = defaultdict(set)
    warehouse = directory.name == 'WareHouse'
    limits = {id(m): lib.thickness(m) for m in sorted(data['meshes'], key=lambda m: m['mesh'])
              if m['collision']}
    for owner, points in level.world_hulls(data, CONTENT, owners=True):
        name = owner.get('mesh', owner['actor']).split('.')[-1]
        for box in level._warehouse_boxes(name, points) if warehouse else slabs(points):
            if warehouse:
                box[2] = max(box[2], 1000)
                box[5] = min(box[5], 1900)
            owners[tuple(round(x, 1) for x in box)].add(id(owner))
    groups = {}
    counts = Counter()
    with (folder/'cover.txt').open('w') as out:
        print('C1', len(boxes), file=out)
        for index, box in enumerate(boxes):
            if len(owners[box]) != 1:
                continue
            actor, = owners[box]
            limit = limits.get(actor, 0)
            if limit:
                group = groups.setdefault(actor, len(groups)+1)
                print(index, group, limit, *box, file=out)
                counts[limit] += 1
    print(directory.name, len(groups), counts, flush=True)


if __name__ == '__main__':
    lib = Cover(CONTENT)
    root = CONTENT/'SA-RE/Umap'
    assets = Path('build/assets')
    export(lib, root/'WareHouse', assets)
    for path in sorted((assets/'maps').glob('*/warehouse.txt')):
        export(lib, root/path.parent.name, path.parent)
