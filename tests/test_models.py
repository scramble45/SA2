"""Check alignment and reach of the local SA2 model and motion exports."""

from pathlib import Path
from struct import Struct
import unittest

import numpy as np


OUT = Path(__file__).resolve().parents[1] / 'build/assets'
BATCH = Struct('<III')


def batches(name):
    with (OUT / (name + '.bin')).open('rb') as file:
        while header := file.read(BATCH.size):
            n, w, h = BATCH.unpack(header)
            if not (0 < n < 100000 and n % 3 == 0 and 0 < w <= 2048 and 0 < h <= 2048):
                raise ValueError('Bad geometry batch')
            file.seek(w*h*3, 1)
            vertices = np.fromfile(file, '<f4', n*8).reshape(n, 8)
            if not np.isfinite(vertices).all():
                raise ValueError('Non-finite vertex data')
            np.testing.assert_allclose(np.linalg.norm(vertices[:, 3:6], axis=1), 1, atol=1e-5)
            yield vertices


@unittest.skipUnless((OUT / 'arms.bin').exists(), 'Build with python3 tools/models.py first')
class ModelTests(unittest.TestCase):
    def test_walk_topology_and_attachment(self):
        base = list(batches('soldier'))
        self.assertEqual(sum(map(len, base)), 26353*3)
        self.assertEqual(len(base), 9)
        for stride in ('soldier-left', 'soldier-right'):
            moving = list(batches(stride))
            self.assertEqual(len(moving), len(base))
            for a, b in zip(base, moving):
                np.testing.assert_array_equal(a[:, 6:], b[:, 6:])
            for a, b in zip(base[-4:], moving[-4:]):
                np.testing.assert_array_equal(a, b)
            self.assertGreater(np.max(np.abs(base[2][:, 0] - moving[2][:, 0])), 5)

    def test_motion_alignment(self):
        gun = list(batches('rifle'))
        self.assertEqual([len(batch)//3 for batch in gun], [9630, 94, 232, 306])
        for file in ('motion.txt', 'magazine.txt'):
            rows = (OUT / file).read_text().splitlines()
            self.assertEqual([row.split()[0] for row in rows],
                             ['idle']*241 + ['fire']*11 + ['reload']*110)
            values = np.loadtxt(OUT / file, usecols=range(1, 8))
            self.assertTrue(np.isfinite(values).all())
            for start, count in ((0, 241), (241, 11), (252, 110)):
                np.testing.assert_allclose(values[start:start+count, 0],
                                           np.arange(count)/30., atol=1.e-6)
        arms = np.concatenate(list(batches('arms')))
        self.assertEqual(len(arms), 22212)
        frames = np.memmap(OUT / 'arms.frames', mode='r', dtype='<f4').reshape(-1, len(arms), 3)
        self.assertEqual(len(frames), 362)
        self.assertTrue(np.isfinite(frames).all())
        np.testing.assert_array_equal(arms[:, :3], frames[0])
        np.testing.assert_allclose(frames[-1], frames[0], atol=.001)
        self.assertGreater(np.max(np.abs(frames[280] - frames[0])), 20)


if __name__ == '__main__':
    unittest.main()
