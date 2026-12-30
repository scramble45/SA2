#!/usr/bin/env python3
"""Read the UE3 870/109 packages shipped in the provided SA2 client."""

import argparse
import json
from collections import Counter, deque
from dataclasses import dataclass, replace
from math import ceil, cos, sin, tau
from pathlib import Path
from struct import calcsize, iter_unpack, unpack_from


@dataclass(frozen=True)
class Entry:
    name: str
    kind: str
    outer: int
    offset: int = 0
    size: int = 0
    archetype: int = 0


def _string(data, offset):
    length, = unpack_from('<i', data, offset)
    pos = offset + 4
    end = pos + (length if length >= 0 else -length * 2)
    if end > len(data):
        raise ValueError('Truncated Unreal string')
    return data[pos:end].decode('utf-16-le' if length < 0 else 'cp949', 'replace').rstrip('\0'), end


class Package:
    """Export/import indices match signed Unreal object references, zero is null."""

    def __init__(self, path):
        path = Path(path)
        self.stem = path.stem
        self.data = b = path.read_bytes()
        if b[:8] != bytes.fromhex('c1832a9e66036d00'):
            raise ValueError(f'{path} is not an SA2 UE3 870/109 package')
        _, pos = _string(b, 12)
        n, start, e, exp, i, imp, dep = unpack_from('<7i', b, pos + 4)
        if (min(n, e, i) < 0 or not 0 < start <= imp <= exp <= dep <= len(b)
                or imp + 28*i != exp or exp + 68*e > dep):
            raise ValueError(f'Unexpected table layout in {path}')
        self.names = []
        for _ in range(n):
            name, start = _string(b, start)
            self.names.append(name)
            start += 8
        if start != imp:
            raise ValueError(f'Unexpected name table size in {path}')
        self.imports = {}
        for idx in range(1, i + 1):
            outer, = unpack_from('<i', b, imp + 16)
            self.imports[-idx] = Entry(self.name(imp + 20), self.name(imp + 8), outer)
            imp += 28
        self.exports = {}
        local_classes = {}
        for idx in range(1, e + 1):
            cls, _, outer = unpack_from('<3i', b, exp)
            arch, _, _, size, offset, _, generations = unpack_from('<7i', b, exp + 20)
            if size < 0 or offset < 0 or offset + size > len(b) or generations < 0:
                raise ValueError(f'Invalid export {idx} in {path}')
            kind = self.imports[cls].name if cls < 0 else 'Class'
            if cls > 0:
                local_classes[idx] = cls
            self.exports[idx] = Entry(self.name(exp + 12), kind, outer, offset, size, arch)
            exp += 68 + 4 * generations
        if exp != dep:
            raise ValueError(f'Unexpected export table size in {path}')
        for idx, cls in local_classes.items():
            self.exports[idx] = replace(self.exports[idx], kind=self.exports[cls].name)

    def string(self, offset):
        return _string(self.data, offset)

    def name(self, offset):
        idx, number = unpack_from('<II', self.data, offset)
        if idx >= len(self.names):
            raise ValueError(f'Unknown name {idx} at {offset:#x}')
        return self.names[idx] + (f'_{number - 1}' if number else '')

    def path(self, index):
        parts = []
        while index:
            if len(parts) > 64:
                raise ValueError('Invalid object nesting')
            obj = (self.imports if index < 0 else self.exports)[index]
            parts.append(obj.name)
            if not obj.outer and index > 0:
                parts.append(self.stem)
            index = obj.outer
        return '.'.join(reversed(parts))

    def properties(self, index):
        """Decode tagged values. Objects are indices. Leave unknown payloads as bytes."""
        obj = self.exports[index]
        outer = self.exports.get(obj.outer)
        if outer and obj.kind.endswith('Component'):
            prefix = 16 if outer.name.startswith('Default__') else 8
        elif outer and outer.kind == 'Level':
            prefix = 26
        else:
            prefix = 4
        return self.tags(obj.offset + prefix, obj.offset + obj.size)

    def tags(self, pos, end):
        props = {}
        data = self.data
        while pos + 8 <= end:
            key = self.name(pos)
            if key == 'None':
                return props, pos + 8
            if pos + 24 > end:
                raise ValueError(f'Truncated tag at {pos:#x}')
            kind = self.name(pos + 8)
            size, idx = unpack_from('<II', data, pos + 16)
            pos += 24
            subtype = None
            if kind in ('StructProperty', 'ByteProperty'):
                if pos + 8 > end:
                    raise ValueError(f'Truncated subtype at {pos:#x}')
                subtype = self.name(pos)
                pos += 8
            if kind == 'BoolProperty':
                size = 1
            if pos + size > end:
                raise ValueError(f'Truncated {key} at {pos:#x}')
            value = data[pos:pos+size]
            if kind == 'BoolProperty':
                value = bool(data[pos])
            elif size == 4 and kind in ('IntProperty', 'ObjectProperty', 'ComponentProperty', 'ClassProperty'):
                value, = unpack_from('<i', data, pos)
            elif size == 4 and kind == 'FloatProperty':
                value, = unpack_from('<f', data, pos)
            elif kind == 'StrProperty':
                value, _ = _string(value, 0)
            elif kind == 'ByteProperty' and size == 1:
                value = data[pos]
            elif kind in ('NameProperty', 'ByteProperty') and size == 8:
                value = self.name(pos)
            elif kind == 'StructProperty':
                layout = {'Vector': '3f', 'Rotator': '3i', 'XVector': '4xf4xf4xf', 'Vector2D': '2f',
                          'Color': '4B', 'LinearColor': '4f', 'Matrix': '16f'}.get(subtype)
                if layout and calcsize('<' + layout) == size:
                    if subtype == 'XVector' and any(unpack_from('<i4xi4xi4x', value)):
                        raise ValueError('Unsupported nonzero XVector high words')
                    value = unpack_from('<' + layout, data, pos)
            props[key if not idx else f'{key}[{idx}]'] = value
            pos += size
        raise ValueError(f'Missing property terminator at {pos:#x}')


def _placement(obj, props):
    factor = props.get('DrawScale', 1.0)
    return dict(actor=obj.name,
                location=props.get('Location', (0, 0, 0)),
                rotation=props.get('Rotation', (0, 0, 0)),
                scale=[factor * x for x in props.get('DrawScale3D', (1, 1, 1))],
                pre_pivot=props.get('PrePivot', (0, 0, 0)))


def _array(data, fmt):
    count, = unpack_from('<I', data)
    if len(data) != 4 + calcsize('<' + fmt) * count:
        raise ValueError('Unexpected array length')
    return list(iter_unpack('<' + fmt, data[4:]))


def hulls(pkg, index, key='AggGeom'):
    """Read the convex elements of a tagged KAggregateGeom."""
    props, _ = pkg.properties(index)
    if key not in props:
        return []
    obj = pkg.exports[index]
    start = pkg.data.index(props[key], obj.offset, obj.offset + obj.size)
    end = start + len(props[key])
    geom, _ = pkg.tags(start, end)
    if not geom.get('ConvexElems'):
        return []
    pos = pkg.data.index(geom['ConvexElems'], start, end)
    count, = unpack_from('<I', pkg.data, pos)
    pos += 4
    result = []
    for _ in range(count):
        convex, pos = pkg.tags(pos, end)
        result.append(_array(convex['VertexData'], '3f'))
    return result


def read_level(directory):
    """Collect placed geometry, spawn points and bot tracks in UE3 world units."""
    level = dict(meshes=[], spawns=[], volumes=[], nodes=[])
    for f in sorted(Path(directory).glob('*.umap')):
        if f.stem.endswith('_Clan'):
            continue
        pkg = Package(f)
        for index, obj in pkg.exports.items():
            if obj.kind == 'StaticMeshActor':
                actor, _ = pkg.properties(index)
                component, _ = pkg.properties(actor['StaticMeshComponent'])
                if not component.get('StaticMesh'):
                    continue
                mesh = _placement(obj, actor)
                mesh['source'] = f.stem
                mesh['mesh'] = pkg.path(component['StaticMesh'])
                mesh['collision'] = (
                    all(actor.get(k, True) for k in ('bCollideActors', 'bBlockActors'))
                    and all(component.get(k, True) for k in ('CollideActors', 'BlockActors', 'BlockNonZeroExtent'))
                )
                mesh['materials'] = []
                if component.get('Materials'):
                    mesh['materials'] = [pkg.path(v) for v, in _array(component['Materials'], 'i')]
                level['meshes'].append(mesh)
            elif obj.kind == 'SA2TeamPlayerStart':
                actor, _ = pkg.properties(index)
                level['spawns'].append(dict(actor=obj.name, team=actor.get('TeamNumber', 0),
                                            location=actor['Location'], rotation=actor.get('Rotation', (0, 0, 0))))
            elif obj.kind == 'BlockingVolume':
                actor, _ = pkg.properties(index)
                volume = _placement(obj, actor)
                volume['hulls'] = hulls(pkg, actor['BrushComponent'], 'BrushAggGeom')
                level['volumes'].append(volume)
            elif obj.kind == 'SA2TrackBotMoveNode':
                actor, _ = pkg.properties(index)
                level['nodes'].append(dict(id=index, location=actor.get('Location', (0, 0, 0)),
                                           layer=actor.get('Layer'), next=actor.get('NextNode'),
                                           root=actor.get('RootNode')))
    return level


def matrix(mesh):
    """Row-major, column-vector 3x4 matrix, in UE3 coordinates (Z up)."""
    pitch, yaw, roll = (r * tau / 65536 for r in mesh['rotation'])
    sp, sy, sr = sin(pitch), sin(yaw), sin(roll)
    cp, cy, cr = cos(pitch), cos(yaw), cos(roll)
    rows = ((cp*cy, sr*sp*cy - cr*sy, -cr*sp*cy - sr*sy),
            (cp*sy, sr*sp*sy + cr*cy, -cr*sp*sy + sr*cy),
            (sp, -sr*cp, cr*cp))
    result = []
    for row, loc in zip(rows, mesh['location']):
        xyz = [r*s for r, s in zip(row, mesh['scale'])]
        result.append(xyz + [loc - sum(r*p for r, p in zip(xyz, mesh['pre_pivot']))])
    return result


def transform(mesh, vertex):
    x, y, z = vertex
    return tuple(a*x + b*y + c*z + d for a, b, c, d in matrix(mesh))


def world_hulls(level, content):
    """Resolve collision separately from visible geometry. Include level blocking brushes."""
    for volume in level['volumes']:
        for convex in volume['hulls']:
            yield volume['actor'], [transform(volume, v) for v in convex]
    packages = {p.stem.casefold(): p for p in Path(content).rglob('*.upk')}
    grouped = {}
    for mesh in level['meshes']:
        if mesh['collision']:
            root = mesh['mesh'].split('.')[0].casefold()
            grouped.setdefault(root, []).append(mesh)
    for key, meshes in sorted(grouped.items()):
        pkg = Package(packages[key])
        lookup = {pkg.path(i).casefold(): i for i, obj in pkg.exports.items() if obj.kind == 'StaticMesh'}
        cache = {}
        for mesh in meshes:
            idx = lookup[mesh['mesh'].casefold()]
            if idx not in cache:
                props, _ = pkg.properties(idx)
                body = props.get('BodySetup')
                cache[idx] = hulls(pkg, body) if body else []
            for convex in cache[idx]:
                yield mesh['mesh'].split('.')[-1], [transform(mesh, v) for v in convex]


def _bounds(points):
    axes = list(zip(*points))
    return [min(values) for values in axes] + [max(values) for values in axes]


def _slices(points, axis, count):
    """Sample a convex hull at slab midpoints. All chords stay inside the hull."""
    lo, hi = min(v[axis] for v in points), max(v[axis] for v in points)
    width = (hi - lo) / count
    for i in range(count):
        center = lo + width*(i + 0.5)
        cross = []
        for a in points:
            for b in points:
                if a[axis] <= center < b[axis]:
                    t = (center - a[axis]) / (b[axis] - a[axis])
                    cross.append(tuple(x + t*(y-x) for x, y in zip(a, b)))
        box = _bounds(cross)
        box[axis] = lo + width*i
        box[axis+3] = lo + width*(i+1)
        yield box


def _warehouse_boxes(name, points):
    box = _bounds(points)
    x, y, z, x1, y1, z1 = box
    if x1 < -1600 or x > 2500 or y1 < -1200 or y > 1080 or z1 < 1150 or z > 1800:
        return
    if name.startswith('COM_Architec_StepA_'):
        # Both team 0 ramps finish just short of the uncollided StepA_Block mesh.
        # Span that landing to the main floor, preserving the two actual doorways.
        for i, step in enumerate(_slices(points, 0, 5)):
            if i == 4:
                step[3] = -928
            yield step
    elif name.startswith('WH_Architec_DoorA_') and x1-x > 64 and y1-y > 64:
        # A single bounding box around an angled door leaf seals the exit.
        yield from _slices(points, 0, 10)
    elif name.startswith('WH_Architec_AisleA_') and x1-x > 500 and 14 < z1-z < 160:
        yield from _slices(points, 0, 12)
    elif name.endswith('OpenCont01_SM02') and z1-z > 200:
        # The tipped container has two sloping sides and a tilted floor and roof.
        # Slice the sides along X and the floor/roof in the direction of rise.
        axis = 2 if z1-z < 300 else 0
        yield from _slices(points, axis, 15)
    elif (x1-x > 64 and y1-y > 64 and
          any(min(abs(v[0]-x), abs(v[0]-x1), abs(v[1]-y), abs(v[1]-y1)) > 4
              or (min(abs(v[0]-x), abs(v[0]-x1)) > 8 and abs(v[1]-y)<1)
              for v in points)):
        axis = 0 if x1-x >= y1-y else 1
        yield from _slices(points, axis, max(2, round(max(x1-x, y1-y)/30)))
    else:
        yield box


def collision_boxes(level, content):
    """Warehouse only. Snap to 0.1 UE units, deduplicate and discard degenerate boxes."""
    # The exposed edge under the red-side step mesh has no simple body.
    # Cover the gap between the asphalt and the upper floor under the steps.
    result = {(-1062.0, -899.0, 1126.1, -928.0, 664.0, 1176.9)}
    for name, points in world_hulls(level, content):
        for box in _warehouse_boxes(name, points):
            box[2] = max(box[2], 1000)
            box[5] = min(box[5], 1900)
            key = tuple(round(x, 1) for x in box)
            if all(hi > lo for hi, lo in zip(key[3:], key[:3])):
                result.add(key)
    return sorted(result)


def check_routes(level, boxes):
    """Check ground-level reachability at 8-unit spacing with a square pawn footprint."""
    if Counter(p['team'] for p in level['spawns']) != {0: 8, 1: 8}:
        raise ValueError('Expected eight starts per team')
    if not level['volumes'] or not level['meshes']:
        raise ValueError('Expected Warehouse LD and ArtData layers')
    cells = {}
    # Collect intersecting solid intervals. Restrict this check to ground routes,
    # ignoring routes requiring jumps, crouches or walking over shipping containers.
    for x, y, z, x1, y1, z1 in boxes:
        if z > 1264 + 128:
            continue
        for u in range(ceil(max(-1600, x-24)/8), ceil(min(2500, x1+24)/8)):
            for v in range(ceil(max(-920, y-24)/8), ceil(min(820, y1+24)/8)):
                cells.setdefault((u, v), []).append((z, z1))
    ground = {}
    for cell, intervals in cells.items():
        top = max((hi for lo, hi in intervals if hi <= 1264), default=None)
        if top is not None and not any(lo < top+128 and hi > top for lo, hi in intervals):
            ground[cell] = top
    starts = [(round(p['location'][0]/8), round(p['location'][1]/8)) for p in level['spawns']]
    if any(start not in ground for start in starts):
        raise ValueError('Player start lacks standing clearance on the ground grid')
    queue = deque([starts[0]])
    seen = set(queue)
    while queue:
        x, y = queue.popleft()
        for cell in ((x+1,y), (x-1,y), (x,y+1), (x,y-1)):
            if cell not in seen and cell in ground and abs(ground[cell] - ground[x, y]) <= 28:
                seen.add(cell)
                queue.append(cell)
    if not seen.issuperset(starts):
        raise ValueError('No continuous ground route between all player starts')


def write_collision(level, content, path):
    """Write a compact text file usable by both the client and the server."""
    boxes = collision_boxes(level, content)
    # Ground connectivity is checked while generating navigation.
    lines = ['box ' + ' '.join(map(str, box)) for box in boxes]
    for spawn in level['spawns']:
        x, y, z = spawn['location']
        floor = max(b[5] for b in boxes if b[0] <= x <= b[3] and b[1] <= y <= b[4] and b[5] <= z)
        if any(x+24>b[0] and x-24<b[3] and y+24>b[1] and y-24<b[4] and
               floor + 128 > b[2] and floor < b[5] for b in boxes):
            raise ValueError(f"Obstructed player start {spawn['actor']}")
        yaw = spawn['rotation'][1] * tau / 65536
        lines.append(f"spawn {spawn['team']} {x:.3f} {y:.3f} {floor} {yaw:.6f}")
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text('\n'.join(lines) + '\n', encoding='ascii')
    return len(boxes)


DEFAULT_MAP = Path(__file__).resolve().parents[1] / 'work/SuddenAttack2/SA2Game/Content/SA-RE/Umap/WareHouse'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path, nargs='?', default=DEFAULT_MAP,
                        help='directory containing the WareHouse level .umap files')
    parser.add_argument('--json', type=Path, help='write placement, bot, volume and spawn data')
    parser.add_argument('--collision', type=Path, help='write Warehouse box and spawn data')
    args = parser.parse_args()
    if not (args.directory / 'Final_WareHouse_P.umap').is_file():
        parser.error(f'Cannot find Final_WareHouse_P.umap in {args.directory}')
    level = read_level(args.directory)
    print(' '.join(f'{len(v)} {k}' for k,v in level.items()))
    if args.json:
        args.json.parent.mkdir(parents=True, exist_ok=True)
        args.json.write_text(json.dumps(level, indent=2) + '\n', encoding='utf8')
    if args.collision:
        count = write_collision(level, args.directory.resolve().parents[2], args.collision)
        print(f'Wrote {count} boxes and {len(level["spawns"])} spawns to {args.collision}')


if __name__ == '__main__':
    main()
