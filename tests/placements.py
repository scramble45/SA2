"""Compare the serialized rendering positions with UE3 actors in the user's map."""
import json
from functools import cache
from pathlib import Path
import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from warehouse import Library, cloth_actors, geometry, read_level

root = Path("work/SuddenAttack2/SA2Game/Content")
source = root / "SA-RE/Umap/WareHouse"
library = Library(root)
level = read_level(source)
directory = Path("build/assets")
exported = json.loads((directory / 'warehouse.json').read_text())
stream = (directory / 'warehouse.bin').read_bytes()
actors = level['meshes'] + list(cloth_actors(source))
assert len(actors) == len(exported['actors']) == 957
assert json.loads(json.dumps(level['spawns'])) == exported['starts']


@cache
def sections(ref):
    return geometry(*library.lookup(ref))


def rotate(x, y, angle):
    return x*np.cos(angle) - y*np.sin(angle), x*np.sin(angle) + y*np.cos(angle)


count = 0
for m, dest in zip(sorted(actors, key=lambda m: m['mesh']), exported['actors'], strict=True):
    assert all(m[k] == dest[k] for k in ('actor', 'source', 'mesh'))
    # Independent calculation in local space, applying one rotation at a time.
    pitch, yaw, roll = np.array(m['rotation']) * (2*np.pi / 65536)
    for (_, _, vertices), out in zip(sections(m['mesh']), dest['sections'], strict=True):
        n = len(vertices)
        assert n == out['vertices']
        x, y, z = ((vertices[:, :3] - m['pre_pivot']) * m['scale']).T
        y, z = rotate(y, z, -roll)
        x, z = rotate(x, z, pitch)
        x, y = rotate(x, y, yaw)
        expected = np.stack((x, y, z), axis=1) + m['location']
        actual = np.frombuffer(stream, '<f4', n * 10, out['offset']).reshape(n, 10)
        np.testing.assert_allclose(actual[:, :3], expected, rtol=1e-7, atol=.0005,
                                   err_msg=m['actor'])
        count += n
assert count == 3 * 399461
print(f"Verified {count} submitted vertices across {len(actors)} Warehouse actors")
