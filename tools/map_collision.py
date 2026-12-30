"""Extract two-team collision and derive bot navigation for the additional UE3 maps."""
import argparse
from collections import defaultdict, deque
from itertools import combinations
import json
from math import ceil, floor, tau, cos, sin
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
    # A tapering ramp can show the full rise on both axes. Prefer an axis
    # with a broad tread at each end over one joining two isolated corners.
    # A flat roof can also have a sloped underside over a stairwell.
    for face in (max, min):
        grades = []
        for i in (0, 1):
            edges = [[p for p in points if abs(p[i]-boundary) <= 1]
                     for boundary in (lo[i], hi[i])]
            heights = [face(p[2] for p in edge) for edge in edges]
            rise = abs(heights[1]-heights[0])
            if rise <= 6:
                continue
            if face is min:
                # A short bevel above an otherwise flat base isn't a ceiling ramp.
                gradient = (heights[1]-heights[0])/span[i]
                if any(p[2] < heights[0]+gradient*(p[i]-lo[i])-1 for p in points):
                    continue
            widths = []
            for edge, height in zip(edges, heights):
                lip = [p[1-i] for p in edge if abs(p[2]-height) <= 1]
                widths.append(max(lip)-min(lip))
            grades.append((i, rise, min(widths) >= 48))
        if not grades:
            continue
        slope, rise, broad = max(grades, key=lambda g: (g[2], g[1]))
        # Ignore narrow trim and sub-step underside changes.
        if face is min and (not broad or span[slope] < 48 or rise <= 28):
            break
        if rise <= span[slope]*1.2:
            axis = slope
            count = max(count, ceil(rise/14), 2)
        break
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
    # The church balcony, ground floor and bridge planks overlap in XY.
    # Preserve each walkable elevation, including sections without simple collision.
    from warehouse import geometry
    from surfaces import Materials, CHANNELS
    library = Materials(content)
    cells = defaultdict(set)
    groups = ('Architec_GroundA_', 'SalvaStep', 'ChurchIn03_', 'ChurchIn04_SM02')
    for m in placements:
        key = m['mesh'].split('.')[-1]
        # This placed mesh is the only floor in the entrance and side aisles.
        # The detailed checkerboard mesh covers just the middle of the nave.
        if 'LOD' in key and key != 'ST_Architec_BuildingA_LODChurchIn03_SM02':
            continue
        ground = m['collision'] and any(k in key for k in groups)
        structure = 'Church' in key or 'BridgeA_WoodBr' in key
        if not (ground or structure) or any(k in key for k in ('Wall', 'Cliiff', 'TireMark')):
            continue
        transform = np.asarray(level.matrix(m))
        for material, slot, vertices in geometry(*library.lookup(m['mesh'])):
            if slot < len(m['materials']) and m['materials'][slot]:
                material = m['materials'][slot]
            wood = structure and (library.material(material) == CHANNELS['Wood']
                                  or 'WoodBr' in material)
            if not (ground or wood):
                continue
            pts = vertices[:, :3] @ transform[:, :3].T + transform[:, 3]
            triangles = pts.reshape(-1, 3, 3)
            normals = vertices[:, 3:6] @ np.linalg.pinv(transform[:, :3])
            upward = normals[:, 2].reshape(-1, 3).mean(axis=1) > 0
            for ij, z in sample_triangles(triangles[upward].tolist(), 20):
                cells[ij].add(z)
    layers = defaultdict(dict)
    for ij, heights in cells.items():
        for z in sorted(heights, reverse=True):
            if not any(z < other <= z+16 for other in heights):
                layers[z][ij] = z
    for cells in layers.values():
        yield from surface_boxes(cells, 20)


def storm_floors(placements, content):
    # The blue courtyard has a solid central tile, but the outer walkways
    # have only visible triangles. Follow those surfaces around the houses.
    from warehouse import Library, geometry
    library = Library(content)
    cells = {}
    for m in placements:
        if not m['collision'] or m['mesh'].split('.')[-1] not in (
                'SV_Architec_FloorA_Blue01_SM02', 'SV_Architec_FloorA_Blue01_SM03',
                'SV_Architec_FloorA_Blue01_SM10'):
            continue
        transform = np.asarray(level.matrix(m))
        for _, _, vertices in geometry(*library.lookup(m['mesh'])):
            pts = vertices[:, :3] @ transform[:, :3].T + transform[:, 3]
            normals = vertices[:, 3:6] @ np.linalg.pinv(transform[:, :3])
            upward = normals[:, 2].reshape(-1, 3).mean(axis=1) > 0
            triangles = pts.reshape(-1, 3, 3)[upward]
            for ij, z in sample_triangles(triangles.tolist(), 12):
                cells[ij] = max(cells.get(ij, z), z)
    yield from surface_boxes(cells, 12)


def mansion_steps(placements, content, hulls):
    """Use the marble treads where one-axis slicing loses the diagonal stairs."""
    from warehouse import Library, geometry
    library = Library(content)
    for suffix, brush in (('SM10', 'BlockingVolume_365'), ('SM04', 'BlockingVolume_62')):
        mesh = next(m for m in placements if m['mesh'].endswith('.MS_Architec_GroundA_LSJGround_'+suffix))
        transform = np.asarray(level.matrix(mesh))
        bounds = level._bounds([p for name, hull in hulls if name == brush for p in hull])
        low, high = np.array(bounds[:3]), np.array(bounds[3:])
        cells = {}
        for material, slot, vertices in geometry(*library.lookup(mesh['mesh'])):
            if slot != 0:  # Slot 1 is the thin molding along each lip.
                continue
            tris = (vertices[:, :3] @ transform[:, :3].T + transform[:, 3]).reshape(-1, 3, 3)
            centers = tris.mean(axis=1)
            within = ((centers >= low) & (centers <= high)).all(axis=1)
            if suffix == 'SM04':
                # The first blue spawn tread intermittently disappears under
                # the next riser, leaving a 34-unit step instead of two.
                within &= centers[:, 2] >= high[2]-2
            for ij, z in sample_triangles(tris[within].tolist(), 12):
                cells[ij] = max(cells.get(ij, z), z)
        if not cells:
            raise ValueError(f'Missing Mansion treads for {brush}')
        for x, y, _, u, v, z in surface_boxes(cells, 12):
            yield x, y, bounds[2], u, v, z


def collision(directory, data, hulls, report):
    result = set()
    for name, points in hulls:
        if directory.name == 'Mansion' and name == 'BlockingVolume_365':
            # The single diagonal ramp becomes a wall under one-axis slicing.
            # Its individual treads are added below from the placed geometry.
            continue
        # These skewed ramps rise across both world axes. A single-axis slice
        # overestimates the lower edge by several times the pawn step height.
        if (name in ('SV_Architec_FloorA_Blue01_SM07', 'SV_Architec_FloorA_Center02_SM01')
                or (name == 'SV_Architec_FloorA_CenterFloor01_SM03'
                    and max(p[2] for p in points) - min(p[2] for p in points) > 28)):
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
    elif directory.name == 'Mansion':
        extra = mansion_steps(data['meshes'], directory.parents[2], hulls)
    elif directory.name == 'Salvatore':
        extra = ground_meshes(data['meshes'], directory.parents[2])
    elif directory.name == 'StormVill':
        extra = storm_floors(data['meshes'], directory.parents[2])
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


def ladder_ends(grid, brush):
    """Find the walkable lip and unobstructed climbing line alongside a LadderVolume."""
    a, b, low, x, y, high = level._bounds([level.transform(brush, v)
                                           for hull in brush['hulls'] for v in hull])
    dx, dy = cos(brush['yaw']), sin(brush['yaw'])
    def xy(t):
        return (round((a+x)/2+t*dx, 3), round((b+y)/2+t*dy, 3))

    ledges = [(t, z) for t in range(-40, 31) for z in grid.floors(*xy(t))
              if high-115 <= z <= high+15 and z > low+120]
    for lip, height in ledges:
        # Stay a few units clear of the lip during ascent. Check the whole
        # capsule path, since some of the brushes also intersect ceilings.
        for t in range(lip-4, -45, -1):
            u, v = xy(t)
            for bottom in grid.floors(u, v):
                if not low-65 <= bottom < min(low+235, height-120):
                    continue
                if any(u+24 > x0 and v+24 > y0 and u-24 < x1 and v-24 < y1
                       and z1 > bottom+.001 and z0 < height+128-.001
                       for x0,y0,z0,x1,y1,z1 in grid.bins[u//128,v//128]):
                    continue
                end, top = lip, height
                for offset, z in ledges:
                    if offset == end+1 and offset-t <= 24 and abs(z-height) <= 16:
                        end, top = offset, z
                return (u, v, bottom, *xy(end), top)
    raise ValueError(f"No safe ladder path for {brush['actor']} at {xy(0)}")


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
    ladders = [ladder_ends(grid, brush) for brush in data['ladders']]
    write_rows(output / 'warehouse.txt', [('box', *b) for b in boxes] +
               [('spawn', *s) for s in spawns] + [('ladder', *ends) for ends in ladders])
    report['ladders'] = ladders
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
