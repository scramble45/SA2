"""Resolve uniform shoot-through materials onto the existing server collision hulls."""
from collections import defaultdict, Counter
from functools import lru_cache
from pathlib import Path

import numpy as np

import level
from map_collision import CONTENT, slabs
from map_art import pass_for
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


def shot_surfaces(lib, data, owners, boxes, limits, out):
    # The movement hulls bridge the truck bed, fence gaps and angled boards
    # on the blue approach. Keep them for walking, trace the placed faces
    # for weapons. Some of the surrounding player blockers also overhang
    # open lanes. For those, collect the visible faces around the brush.
    props = {'OldTruckA01', 'FabricFanceSet01', 'ConPlywoodSetA05', 'GarbageContA01',
             'MetalBoxA_WeaponBox03', 'OldCartA01', 'BoxCollision02', 'ConPillar02',
             'MarketentWallD04', 'MosqBuildingA02', 'MosqBuildingA03', 'OldCarColl01',
             'MosqBridgeIN01', 'MosqINDoor02', 'SignsFrame01', 'MosqentWallA01'}
    meshes = {id(m): m for m in data['meshes'] if m['collision'] and
              any('_' + name + '_SM' in m['mesh'] for name in props)}
    brush_names = {f'BlockingVolume_{n}' for n in (
        34, 37, 41, 61, 62, 63, 64, 65, 72, 73, 76, 88, 89, 90, 91, 92, 133, 145, 148)}
    brushes = {id(v) for v in data['volumes'] if v['actor'] in brush_names}
    replace = {}
    for i, box in enumerate(boxes):
        if len(owners[box]) == 1:
            actor, = owners[box]
            if actor in brushes or (actor in meshes and not limits[actor]):
                replace[i] = actor
    triangles = []
    regions = np.array([boxes[i] for i, actor in replace.items() if actor in brushes])
    if len(regions) == 0:
        raise ValueError('Missing Cross Counter movement brushes')
    @lru_cache(maxsize=32)
    def faces(ref):
        return geometry(*lib.lookup(ref))

    for mesh in sorted(data['meshes'], key=lambda m: m['mesh']):
        matrix = np.asarray(level.matrix(mesh))
        for mat, _, vertices in faces(mesh['mesh']):
            if not len(vertices) or pass_for(mesh['mesh'], mat) not in (1, 2):
                continue
            xyz = (vertices[:, :3] @ matrix[:, :3].T + matrix[:, 3]).reshape(-1, 3, 3)
            if id(mesh) not in meshes:
                lo, hi = xyz.min(axis=1), xyz.max(axis=1)
                overlap = np.zeros(len(xyz), bool)
                for region in regions:
                    overlap |= ((hi >= region[:3]-2) & (lo <= region[3:]+2)).all(axis=1)
                xyz = xyz[overlap]
            triangles.extend(xyz.reshape(-1, 9))
    if not triangles:
        raise ValueError('Missing Cross Counter shot geometry')
    print('C2', len(boxes), len(replace), len(triangles), file=out)
    for i in replace:
        print(i, *boxes[i], file=out)
    # Spatially adjacent batches let the server skip most triangles at once.
    xyz = np.asarray(triangles)
    centers = xyz.reshape(-1, 3, 3).mean(axis=1)
    order = np.lexsort((centers[:, 2], centers[:, 1] // 32, centers[:, 0] // 32))
    np.savetxt(out, xyz[order], fmt='%.9g')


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
    path = folder/'cover.txt'
    with path.with_suffix('.tmp').open('w') as out:
        if directory.name == 'CrossCounter':
            shot_surfaces(lib, data, owners, boxes, limits, out)
        else:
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
    path.with_suffix('.tmp').replace(path)
    print(directory.name, len(groups), counts, flush=True)


if __name__ == '__main__':
    lib = Cover(CONTENT)
    root = CONTENT/'SA-RE/Umap'
    assets = Path('build/assets')
    export(lib, root/'WareHouse', assets)
    for path in sorted((assets/'maps').glob('*/warehouse.txt')):
        export(lib, root/path.parent.name, path.parent)
