"""Compare the server's skeletal hit centers with all rendered movement banks."""
from pathlib import Path
import struct
import sys
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import ak47, hit_nodes, models, secondary, sidearms


def centers(path, indices, points):
    with path.open('rb') as stream:
        magic, vertices, count, clips = struct.unpack('<4sIII', stream.read(16))
        if magic not in (b'HIT1', b'PSE1') or clips != 176:
            raise ValueError('Invalid pose table')
        stream.seek(vertices * 32, 1)
        for _ in range(clips):
            name, frames, seconds = struct.unpack('<16sIf', stream.read(24))
            transforms = np.fromfile(stream, '<f4', frames * count * 12).reshape(frames, count, 3, 4)
            yield (name, seconds), (transforms[:, indices] @ points[..., None])[..., 0] * .7


class HitNodes(unittest.TestCase):
    def test_alignment(self):
        assets = models.ROOT / 'build/assets'
        pkg = models.Package(next(models.SOURCE.rglob('SA2DamageWeightTables.upk')))
        with ak47.source() as archive:
            for gender, index in [('Male', 3), ('Female', 2)]:
                rows = list(hit_nodes.settings(pkg, index))
                anim = secondary.third_person(models.SOURCE, gender)
                path = assets / 'hit-nodes' / gender
                nodes = [line.split() for line in path.with_suffix('.nodes').read_text().splitlines()]
                self.assertEqual([n[0] for n in nodes], [row['BoneNickname'] for row in rows])
                ids = [int(n[1]) for n in nodes]
                pts = np.array([n[2:5] + [1] for n in nodes], float)
                server = list(centers(path.with_suffix('.pose'), ids, pts))
                for key in sidearms.FAMILIES:
                    if not key.startswith(gender[0].lower()):
                        continue
                    bones, _, _, parts, _ = sidearms.body_model(archive, models.SOURCE, key, gender, anim)
                    _, _, inverse, origin = next(iter(parts.values()))
                    names = [name.decode() for name in bones['f0']]
                    indices = [names.index(row['BoneName']) for row in rows]
                    points = np.array([[*(origin[i] + inverse[i].T @ row['BoneOffset']), 1.]
                                       for i, row in zip(indices, rows)])
                    source = assets / 'movement' / sidearms.family_path(key, 'soldier')
                    exported = [line.split() for line in source.with_suffix('.nodes').read_text().splitlines()]
                    self.assertEqual([n[0] for n in exported], [n[0] for n in nodes], key)
                    self.assertEqual([int(n[1]) for n in exported], indices, key)
                    np.testing.assert_allclose(np.array([n[2:5] for n in exported], float),
                                               points[:, :3], atol=1e-5, err_msg=key)
                    self.assertEqual([n[5:] for n in exported], [n[5:] for n in nodes], key)
                    worst = 0
                    for (a, x), (b, y) in zip(server, centers(source.with_suffix('.pose'), indices, points), strict=True):
                        self.assertEqual(a, b)
                        worst = max(worst, np.linalg.norm(x-y, axis=2).max())
                    print(key, worst)
                    self.assertLess(worst, .01, key)


if __name__ == '__main__':
    unittest.main()
