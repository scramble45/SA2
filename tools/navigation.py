#!/usr/bin/env python3
"""Build Warehouse ground navigation from the shared collision model."""
import argparse
from collections import defaultdict, deque
from math import ceil
from pathlib import Path

import numpy as np


# A denser raster is used for clearance tests than for final waypoints.
STEP = 4
X0, Y0 = -1600, -920
W, H = (2500-X0)//STEP, (820-Y0)//STEP
RADIUS, HEIGHT, MAX_STEP = 24, 128, 28
# Main floor at 1242, including low thresholds and the 1263 container lip.
GROUND_LIMIT = 1264
LINK = 56


def read_collision(path):
    boxes, spawns = [], []
    for line in Path(path).read_text(encoding='ascii').splitlines():
        kind, *values = line.split()
        if kind == 'box' and len(values) == 6:
            boxes.append(tuple(map(float, values)))
        elif kind == 'spawn' and len(values) == 5:
            spawns.append(tuple(map(float, values[1:4])))
        else:
            raise ValueError('Bad collision record: ' + line)
    if not boxes or len(spawns) != 16:
        raise ValueError('Expected Warehouse collision boxes and sixteen player starts')
    return boxes, spawns


def raster(boxes):
    """Support at actual pawn width. Add a safety margin around vertical blockers."""
    def area(box, r):
        x, y, _, a, b, _ = box
        return np.s_[max(0, ceil((y-r-Y0)/STEP)):max(0, ceil((b+r-Y0)/STEP)),
                     max(0, ceil((x-r-X0)/STEP)):max(0, ceil((a+r-X0)/STEP))]

    # Use only the connected ground floor. Exclude surfaces that require jumping
    # or climbing, especially the overhead vent ducts and stacks of crates.
    ground = np.zeros((H, W))
    for box in boxes:
        if box[5] <= GROUND_LIMIT:
            cells = area(box, RADIUS)
            ground[cells] = np.maximum(ground[cells], box[5])
    valid = ground > 0
    for box in boxes:
        if box[5] > GROUND_LIMIT:
            cells = area(box, RADIUS + STEP)
            valid[cells] &= ground[cells] + HEIGHT <= box[2]
    ground[~valid] = 0
    return ground


def clear(ground, start, end):
    """Check along each edge, including intermediate heights on the entry stairs."""
    x, y = start
    a, b = end
    n = max(abs(a-x), abs(b-y), 1)
    z = ground[y, x]
    for i in range(1, n+1):
        next_z = ground[y+round(i*(b-y)/n), x+round(i*(a-x)/n)]
        if not next_z or abs(z-next_z) > MAX_STEP:
            return False
        z = next_z
    return True


def grid(ground):
    """A 32-unit lattice with more samples at the four offset door leaves."""
    nodes = []
    for y, x in zip(*np.nonzero(ground)):
        x, y = int(x), int(y)
        wx, wy = x*STEP+X0, y*STEP+Y0
        door = (-990 < wx < -780 or 1730 < wx < 1930) and (-550 < wy < -370 or 140 < wy < 310)
        spacing = 12 if door else 32
        if wx % spacing == 0 and wy % spacing == 0:
            nodes.append((x, y))
    return nodes


def links(ground, nodes):
    """Symmetric neighborhood links, with one representative per compass sector."""
    reach = LINK//STEP
    buckets = defaultdict(list)
    choices = [dict() for _ in nodes]
    for i, (x, y) in enumerate(nodes):
        for u in range(x//reach-1, x//reach+2):
            for v in range(y//reach-1, y//reach+2):
                for j in buckets.get((u, v), ()):
                    a, b = nodes[j]
                    dx, dy = a-x, b-y
                    d = dx*dx + dy*dy
                    if d > reach*reach or not clear(ground, nodes[i], nodes[j]):
                        continue
                    scale = max(abs(dx), abs(dy))
                    sx, sy = round(dx / scale), round(dy / scale)
                    for src, dst, key in ((i, j, (sx, sy)), (j, i, (-sx, -sy))):
                        if key not in choices[src] or d < choices[src][key][0]:
                            choices[src][key] = d, dst
        buckets[x//reach, y//reach].append(i)
    graph = [set() for _ in nodes]
    for i, directions in enumerate(choices):
        for _, j in directions.values():
            graph[i].add(j)
            graph[j].add(i)
    return graph


def connected(graph, first):
    seen, queue = {first}, deque([first])
    while queue:
        for j in graph[queue.popleft()]:
            if j not in seen:
                seen.add(j)
                queue.append(j)
    return seen


def build(path, output):
    boxes, spawns = read_collision(path)
    ground = raster(boxes)
    nodes = grid(ground)
    if not nodes:
        raise ValueError('No walkable Warehouse ground')
    graph = links(ground, nodes)
    starts = []
    for x, y, z in spawns:
        u, v = round((x-X0)/STEP), round((y-Y0)/STEP)
        if not (0 <= u < W and 0 <= v < H) or not ground[v, u] or abs(ground[v, u]-z) > MAX_STEP:
            raise ValueError(f'No ground at spawn {x}, {y}')
        i = min(range(len(nodes)), key=lambda j: (nodes[j][0]-u)**2 + (nodes[j][1]-v)**2)
        if not clear(ground, (u, v), nodes[i]):
            raise ValueError(f'Unreachable first waypoint near {x}, {y}')
        starts.append(i)
    keep = connected(graph, starts[0])
    if not keep.issuperset(starts):
        raise ValueError('Disconnected spawn areas')
    ids = {old: new for new, old in enumerate(sorted(keep))}
    lines = []
    for i in ids:
        x, y = nodes[i]
        neighbors = ' '.join(str(ids[j]) for j in sorted(graph[i]))
        lines.append(f'{x*STEP+X0} {y*STEP+Y0} {ground[y,x]:.1f} {neighbors}')
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text('\n'.join(lines)+'\n', encoding='ascii')
    print(f'Wrote {len(lines)} connected nodes and verified {len(starts)} spawn routes in {output}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--collision', type=Path, default=Path('build/assets/warehouse.txt'))
    parser.add_argument('--output', type=Path, default=Path('build/assets/navigation.txt'))
    args = parser.parse_args()
    build(args.collision, args.output)
