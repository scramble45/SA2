"""Extract two-team collision and derive bot navigation for the additional UE3 maps."""
import argparse
from collections import defaultdict, deque
from itertools import combinations
import json
from math import ceil, floor, tau
from pathlib import Path
from struct import unpack_from

import numpy as np

import level

ROOT = Path(__file__).resolve().parents[1]
CONTENT = level.DEFAULT_MAP.parents[2]
DESTINATION = ROOT / 'build/assets/maps'


def slabs(points):
    """Cut ramps along the direction of rise, and diagonal walls along their long axis."""
    bounds = level._bounds(points)
    lo, hi = bounds[:3], bounds[3:]
    span = [b-a for a, b in zip(lo, hi)]
    # Some brushes extend to the editor's world boundary, far outside the playable area.
    if max(map(abs, bounds)) > 30000 or min(span) < .05:
        return
    corners = {(p[0] > lo[0]+1, p[1] > lo[1]+1)
               for p in points if all(min(p[i]-lo[i], hi[i]-p[i]) <= 1 for i in (0, 1))}
    axis = int(span[1] > span[0])
    count = ceil(span[axis]/32) if len(corners) < 4 else 1
    # Measure variation in the *upper* face at opposite ends of each horizontal axis.
    # A flat wall can have a large height with no change of elevation along its length.
    rise = []
    for i in (0, 1):
        rise.append(abs(max(p[2] for p in points if p[i] < lo[i]+1)
                        - max(p[2] for p in points if p[i] > hi[i]-1)))
    slope = int(rise[1] > rise[0])
    if 6 < rise[slope] <= span[slope]*1.2:
        axis = slope
        count = max(count, ceil(rise[slope]/14), 2)
    if count > 1:
        yield from level._slices(points, axis, count)
    else:
        yield bounds


def surface_boxes(cells, size, x0=0., y0=0.):
    """Merge adjacent equal elevations into horizontal runs, then matching rows into rectangles."""
    rows = defaultdict(list)
    for (x, y), height in cells.items():
        rows[y, height].append(x)
    runs = defaultdict(list)
    def intervals(indices):
        indices.sort()
        start = indices[0]
        for a, b in zip(indices, indices[1:]):
            if b != a+1:
                yield start, a+1
                start = b
        yield start, indices[-1]+1

    for (y, height), xs in rows.items():
        for start, end in intervals(xs):
            runs[start, end, height].append(y)
    for (x, end, height), ys in runs.items():
        for y, last in intervals(ys):
            yield (x0+x*size, y0+y*size, height-16, x0+end*size, y0+last*size, height)


def terrain(directory):
    p = level.Package(directory / 'Final_MGarden_ArtData.umap')
    index = next(i for i, obj in p.exports.items() if obj.kind == 'TerrainComponent')
    offset = p.properties(index)[1]
    count, = unpack_from('<I', p.data, offset)
    if count != 65*65:
        raise ValueError('Unexpected MGarden terrain dimensions')
    vertices = np.frombuffer(p.data, '<f4', count*3, offset+4).reshape(65, 65, 3)
    x0, y0 = map(float, vertices[0, 0, :2])
    for axis in range(2):
        if not np.allclose(np.diff(vertices[:, :, axis], axis=1-axis), 76.8, atol=.001):
            raise ValueError('Unexpected MGarden grid spacing')
    grid = {(x, y): 4*round(float(vertices[y:y+2, x:x+2, 2].mean())/4)
            for y in range(64) for x in range(64)}
    yield from surface_boxes(grid, 76.8, x0, y0)


def sample_triangles(triangles, size):
    """Rasterize walkable triangles at cell centers and quantize to four UE units."""
    for (x, y, z), (bx, by, bz), (cx, cy, cz) in triangles:
        u, v, w = bx-x, by-y, bz-z
        r, s, t = cx-x, cy-y, cz-z
        det = u*s - v*r
        if abs(det) < .001 or (w*s - t*v)**2 + (u*t - w*r)**2 > det**2:
            continue
        for i in range(ceil(min(x, bx, cx)/size-.5), floor(max(x, bx, cx)/size-.5)+1):
            for j in range(ceil(min(y, by, cy)/size-.5), floor(max(y, by, cy)/size-.5)+1):
                dx, dy = (i+.5)*size-x, (j+.5)*size-y
                a, b = (dx*s - dy*r)/det, (u*dy - v*dx)/det
                if min(a, b, 1-a-b) >= -1e-5:
                    yield (i, j), 4*round((z + a*w + b*t)/4)


def ground_meshes(placements, content):
    # Several Salvatore ground meshes lack simple convex bodies. Use the
    # highest visible walkable triangle from each selected ground group.
    from warehouse import Library, geometry
    library = Library(content)
    cells = {}
    groups = ('Architec_GroundA_', 'SalvaStep', 'ChurchIn03_', 'ChurchIn04_SM02')
    for m in placements:
        key = m['mesh'].split('.')[-1]
        if not m['collision'] or not any(k in key for k in groups):
            continue
        if any(k in key for k in ('Wall', 'Cliiff', 'TireMark', 'LOD')):
            continue
        transform = np.asarray(level.matrix(m))
        for _, _, vertices in geometry(*library.lookup(m['mesh'])):
            pts = vertices[:, :3] @ transform[:, :3].T + transform[:, 3]
            for ij, z in sample_triangles(pts.reshape(-1, 3, 3).tolist(), 40):
                cells[ij] = max(cells.get(ij, z), z)
    yield from surface_boxes(cells, 40)


def collision(directory, data, hulls, report):
    result = set()
    for name, points in hulls:
        # These skewed ramps rise across both world axes. A single-axis slice
        # overestimates the lower edge by several times the pawn step height.
        if name in ('SV_Architec_FloorA_Blue01_SM07', 'SV_Architec_FloorA_Center02_SM01'):
            cells = {}
            for ij, z in sample_triangles(combinations(points, 3), 20):
                cells[ij] = max(cells.get(ij, z), z)
            result.update(surface_boxes(cells, 20))
            continue
        for b in slabs(points):
            # A 24-unit square footprint clips the angled brush at start 2 by
            # 2.574 units on the Y axis. Keep the original spawn transform.
            if (directory.name == 'Salvatore' and name == 'BlockingVolume_23'
                    and -5600 < b[0] < -5580 and -1273 < b[4] < -1271):
                b[4] = -1275
                report['trimmed_brush'] = name
            result.add(tuple(round(x, 1) for x in b))
    result = {b for b in result if all(a < c for a, c in zip(b[:3], b[3:]))}
    report['hulls'] = len(hulls)
    report['extreme_hulls_skipped'] = sum(max(map(abs, level._bounds(p))) > 30000 for _, p in hulls)
    report['hull_boxes'] = len(result)
    extra = ()
    if directory.name == 'MGarden':
        extra = terrain(directory)
    elif directory.name == 'Salvatore':
        extra = ground_meshes(data['meshes'], directory.parents[2])
    result.update(tuple(round(x, 1) for x in b) for b in extra)
    report['surface_boxes'] = len(result)-report['hull_boxes']
    return sorted(result)


class Grid:
    """Find distinct supporting surfaces with standing room at a horizontal point."""
    def __init__(self, boxes):
        self.bins = defaultdict(list)
        for box in sorted(boxes, key=lambda b: -b[5]):
            for i in range(floor((box[0]-40)/128), floor((box[3]+40)/128)+1):
                for j in range(floor((box[1]-40)/128), floor((box[4]+40)/128)+1):
                    self.bins[i, j].append(box)

    def floors(self, x, y, margin=0):
        ceiling = float('inf')
        edge = []
        for a, b, c, d, e, f in self.bins.get((x//128, y//128), ()):
            if x+24+margin > a and y+24+margin > b and x-24-margin < d and y-24-margin < e:
                if x+24 > a and y+24 > b and x-24 < d and y-24 < e:
                    if f+128 <= ceiling+.001 and not any(h > f+28.001 and l < f+128 for l, h in edge):
                        yield f
                    ceiling = min(ceiling, c)
                else:
                    # Allow the edge to graze a stair riser up to the step height.
                    edge.append((c, f))


def starts(grid, actors):
    spawns = []
    for actor in actors:
        x, y, z = actor['location']
        x, y = round(x, 3), round(y, 3)
        possible = [f for f in grid.floors(x, y) if abs(f+66-z) < 48]
        if not possible:
            raise ValueError(f"No support at {actor['actor']} {x} {y} {z}")
        ground = min(possible, key=lambda h: abs(h+66-z))
        spawns.append((actor['team'], x, y, ground, round(actor['rotation'][1]*tau/65536, 6)))
    return spawns


def navigation(grid, spawns, spacing=32, margin=10):
    """Flood-fill from the player starts with more than one walkable layer per XY."""
    cache = {}
    graph = {}
    queue = deque()
    seeds = [spawn[1:4] for spawn in spawns]

    def floors(x, y):
        if (x, y) not in cache:
            cache[x, y] = tuple(grid.floors(x, y, margin))
        return cache[x, y]

    def visit(pos):
        if pos not in graph:
            graph[pos] = set()
            queue.append(pos)

    def connect(p, a, b):
        x, y, z = p
        for h in floors(a, b):
            if abs(h-z) > 48:
                continue
            q = (a, b, h)
            if q == p or q in graph[p]:
                continue
            # Midpoint testing avoids tunneling across steps and thin diagonal walls.
            for middle in floors((x+a)*.5, (y+b)*.5):
                if abs(middle-z) <= 28.001 and abs(middle-h) <= 28.001:
                    visit(q)
                    graph[p].add(q)
                    graph[q].add(p)
                    break

    for seed in seeds:
        graph.setdefault(seed, set())
        x, y, _ = seed
        for pad in (0, 1):
            for i in range(floor(x/spacing)-pad, ceil(x/spacing)+1+pad):
                for j in range(floor(y/spacing)-pad, ceil(y/spacing)+1+pad):
                    connect(seed, i*spacing, j*spacing)
            if graph[seed]:
                break
    while queue:
        p = queue.popleft()
        for dx in (-spacing, 0, spacing):
            for dy in (-spacing, 0, spacing):
                if dx or dy:
                    connect(p, p[0]+dx, p[1]+dy)
    # Reject disconnected starts so that each published graph can be walked
    # from either team. The flood fill only creates nodes reachable from seeds.
    reachable = {seeds[0]}
    queue.append(seeds[0])
    while queue:
        for q in graph[queue.popleft()]:
            if q not in reachable:
                queue.append(q)
                reachable.add(q)
    missing = [p for p in seeds if p not in reachable]
    if missing:
        raise ValueError(f"Disconnected start positions: {missing}")
    nodes = sorted(reachable)
    lookup = {p: i for i, p in enumerate(nodes)}
    edges = [sorted(lookup[q] for q in graph[p]) for p in nodes]
    return nodes, edges


def write_rows(path, rows):
    with path.open('w', encoding='ascii', newline='\n') as out:
        for row in rows:
            print(*row, file=out)


def export(directory, data, hulls, destination):
    report = {'map': directory.name}
    boxes = collision(directory, data, hulls, report)
    grid = Grid(boxes)
    spawns = starts(grid, data['spawns'])
    report['boxes'] = len(boxes)
    report['nav_margin'] = 4 if directory.name == 'NigerDelta' else 10
    nodes, edges = navigation(grid, spawns, margin=report['nav_margin'])
    output = destination / directory.name
    output.mkdir(parents=True, exist_ok=True)
    write_rows(output / 'warehouse.txt', [('box', *b) for b in boxes] + [('spawn', *s) for s in spawns])
    write_rows(output / 'navigation.txt', ((*p, *links) for p, links in zip(nodes, edges)))
    report.update(nodes=len(nodes), connected=len(spawns), starts=[
        dict(actor=a['actor'], team=s[0], original=a['location'], feet=s[1:4], yaw=s[4])
        for a, s in zip(data['spawns'], spawns)])
    (output / 'collision.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf8')
    print(f"{directory.name}: {len(boxes)} boxes, {len(nodes)} nodes, "
          f"{len(spawns)} starts connected", flush=True)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=CONTENT)
    parser.add_argument('--out', type=Path, default=DESTINATION)
    parser.add_argument('maps', nargs='*', help='UE3 map directories, default all additional PvP maps')
    args = parser.parse_args()
    root = args.content.resolve() / 'SA-RE/Umap'
    if not root.is_dir():
        parser.error(f"Missing supplied UE3 map directory {root}")
    unknown = sorted(set(args.maps) - {d.name for d in root.iterdir() if d.is_dir()})
    if unknown:
        parser.error(f"Unknown map directories: {', '.join(unknown)}")
    for directory in sorted(root.iterdir()):
        if not directory.is_dir() or (args.maps and directory.name not in args.maps):
            continue
        if directory.name == 'WareHouse':
            continue
        data = level.read_level(directory)
        if {s['team'] for s in data['spawns']} != {0, 1}:
            print(f"Skipping {directory.name}, no opposing team starts")
            continue
        hulls = list(level.world_hulls(data, args.content))
        export(directory, data, hulls, args.out)


if __name__ == '__main__':
    main()
