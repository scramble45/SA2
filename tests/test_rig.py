"""Validate the on-disk 18-joint corpse rigs against the original body streams."""

import re
import sys
from struct import Struct
import unittest

import numpy as np

if __package__:
    from .test_models import OUT, batches, stream
    from .test_sidearms import FAMILIES
else:
    from test_models import OUT, batches, stream
    from test_sidearms import FAMILIES


HEADER = Struct('<4sII')
VERTEX = np.dtype([('rest', '<f4', 3), ('segments', 'u1', 4), ('weights', '<f4', 4)])
PARENTS = np.array([-1, 0, 1, 2, 2, 4, 5, 2, 7, 8, 0, 10, 11, 12, 0, 14, 15, 16])


def read_rig(name):
    with (OUT / (name + '.rig')).open('rb') as file:
        magic, n, count = HEADER.unpack(file.read(12))
        if magic != b'RIG1' or n != 18 or not 0 < count < 100000:
            raise ValueError(f'Invalid rig header in {name}')
        joints = np.fromfile(file, '<f4', 3 * n).reshape(n, 3)
        vertices = np.fromfile(file, VERTEX, count)
        fall = np.fromfile(file, '<f4', 9 * 18 * 3).reshape(9, 18, 3)
        if not np.isfinite(fall).all() or fall[-1, 3, 2] > 50:
            raise ValueError('Invalid fall samples')
        if len(vertices) != count or file.read(1):
            raise ValueError(f'Invalid vertex buffer size in {name}')
    return joints, vertices


@unittest.skipUnless((OUT / 'soldier.rig').exists(), 'Build with python3 tools/ragdoll.py first')
class RigTests(unittest.TestCase):
    def test_movement_joint_order(self):
        sys.path.insert(0, str(OUT.parents[1]))
        try:
            from tools.ragdoll import joint_names
        finally:
            sys.path.pop(0)
        root = OUT / 'movement'
        if not (root / 'soldier.bones').exists():
            self.skipTest('Run tools/locomotion.py first')
        source = (OUT.parents[1] / 'client/locomotion.hpp').read_text()
        for prefix in FAMILIES:
            with self.subTest(family=prefix):
                base = root / (prefix + 'soldier')
                labels = base.with_suffix('.bones').read_text().splitlines()
                with base.with_suffix('.motion').open('rb') as f:
                    _, _, spine, _ = Struct('<4sIII').unpack(f.read(16))
                female = '/f_' in prefix
                key = 'female' if female else 'legsFirst' if spine == 17 else 'male'
                values = source.split('Order ' + key + '{', 1)[1].split('}', 1)[0]
                actual = [labels[int(i)] for i in values.split(',')]
                self.assertEqual(actual, joint_names('Female' if female else 'Male'))

    def test_mass_distribution(self):
        sys.path.insert(0, str(OUT.parents[1]))
        try:
            from tools.ragdoll import inverse_masses, models
        finally:
            sys.path.pop(0)
        if not models.SOURCE.exists():
            self.skipTest('Source physics assets unavailable')
        source = (OUT.parents[1] / 'client/ragdoll.hpp').read_text()
        for gender in ('Male', 'Female'):
            data = source.split('Weights ' + gender.lower() + 'MassInv = {', 1)[1].split('}', 1)[0]
            values = [float(s) for s in re.findall(r'(\d+\.\d+)f', data)]
            np.testing.assert_allclose(values, inverse_masses(models.SOURCE, gender), atol=5.1e-6)

    def test_rest_mesh(self):
        for prefix in FAMILIES:
            name = prefix + 'soldier'
            with self.subTest(name=name):
                _, body = read_rig(name)
                sizes = [len(b) for b in batches(name)]
                self.assertEqual(len(body), sum(sizes[:-4]))
                self.assertEqual(body.itemsize, 32)
                source = stream(name + '-death', 10, sum(sizes))
                np.testing.assert_array_equal(body['rest'], source[0, :len(body)])

    def test_joint_order(self):
        for prefix in FAMILIES:
            with self.subTest(family=prefix):
                j, _ = read_rig(prefix + 'soldier')
                self.assertTrue(np.isfinite(j).all())
                lengths = np.linalg.norm(j[1:] - j[PARENTS[1:]], axis=1)
                self.assertTrue(np.all((9 < lengths) & (lengths < 50)))
                self.assertTrue(np.all(j[[4, 5, 6, 10, 11, 12, 13], 1] < 0))
                self.assertTrue(np.all(j[[7, 8, 9, 14, 15, 16, 17], 1] > 0))
                self.assertTrue(np.all(j[[13, 17], 2] < 10))
                self.assertGreater(j[3, 2], 145)
                self.assertLess(j[3, 2], 155)
        j, _ = read_rig('soldier')
        np.testing.assert_allclose(j[[0, 3]], [[40.07, 2.29, 86.54], [69.13, -.28, 150.43]], atol=.01)

    def test_influences(self):
        for prefix in FAMILIES:
            with self.subTest(family=prefix):
                j, body = read_rig(prefix + 'soldier')
                ids, weights = body['segments'], body['weights']
                self.assertEqual(set(np.unique(ids)), set(range(18)))
                self.assertTrue(np.all(weights >= 0))
                np.testing.assert_array_equal(ids == 0, weights == 0)
                np.testing.assert_allclose(weights.sum(axis=1), 1., atol=2e-7)
                self.assertTrue(np.all(np.diff(weights, axis=1) <= 0))
                # Check that each dominant segment is close to the vertices it drives.
                first = ids[:, 0]
                start = j[PARENTS[first]]
                axis, offset = j[first] - start, body['rest'] - start
                u = np.sum(axis * offset, axis=1) / np.sum(axis * axis, axis=1)
                error = offset - np.clip(u, 0, 1)[:, None] * axis
                self.assertLess(np.linalg.norm(error, axis=1).max(), 42)


if __name__ == '__main__':
    unittest.main()
