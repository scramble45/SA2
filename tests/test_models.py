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


def stream(name, rows, count):
    frames = np.memmap(OUT / (name + '.frames'), mode='r', dtype='<f4')
    return frames.reshape(rows, count, 3)


def radii(vertices):
    return np.linalg.norm(vertices[:, :3] - vertices[0, :3], axis=1)


@unittest.skipUnless((OUT / 'arms.bin').exists(), 'Build with python3 tools/models.py first')
class ModelTests(unittest.TestCase):
    def test_soldier_frames(self):
        gun = np.concatenate(list(batches('rifle')))
        for name, count, groups in [('soldier', 79059, 9), ('red-soldier', 78984, 11)]:
            base = list(batches(name))
            self.assertEqual(sum(map(len, base)), count)
            self.assertEqual(len(base), groups)
            self.assertAlmostEqual(max(b[:, 2].max() for b in base), 171.15, delta=.02)
            walk = stream(name, 20, count)
            crouch = stream(name + '-crouch', 31, count)
            death = stream(name + '-death', 10, count)
            for clip in (walk, crouch, death):
                self.assertTrue(np.isfinite(clip).all())
                # The final four batches must move rigidly with the hand socket.
                for row in (0, len(clip)//2, -1):
                    weapon = clip[row, -len(gun):]
                    np.testing.assert_allclose(radii(gun), radii(weapon), atol=.0001)
            self.assertGreater(np.max(np.abs(walk[5, :, 0] - walk[15, :, 0])), 40)
            self.assertAlmostEqual(walk[5, :, 0].max(), 99.91, delta=.02)
            self.assertAlmostEqual(crouch[0, :, 2].max(), 131.13, delta=.02)
            self.assertGreater(crouch[1:, :, 2].max(), 135)
            self.assertLess(death[-1, :-len(gun), 2].max(), 50)

    def test_motion_alignment(self):
        gun = list(batches('rifle'))
        self.assertEqual([len(batch)//3 for batch in gun], [9630, 94, 232, 306])
        for file in ('motion.txt', 'magazine.txt'):
            rows = (OUT / file).read_text().splitlines()
            self.assertEqual([row.split()[0] for row in rows],
                             ['idle']*241 + ['fire']*11 + ['reload']*110+['reload1']*110+['select']*34)
            values = np.loadtxt(OUT / file, usecols=range(1, 8))
            self.assertTrue(np.isfinite(values).all())
            for start, count in ((0, 241), (241, 11), (252, 110), (362, 110)):
                np.testing.assert_allclose(values[start:start+count, 0],
                                           np.arange(count)/30., atol=1.e-6)

    def test_arm_frames(self):
        for name, count in [('arms', 22212), ('red-arms', 20694)]:
            arms = np.concatenate(list(batches(name)))
            self.assertEqual(len(arms), count)
            frames = stream(name, 506, count)
            self.assertTrue(np.isfinite(frames).all())
            np.testing.assert_array_equal(arms[:, :3], frames[0])
            np.testing.assert_allclose(frames[361], frames[0], atol=.001)
            self.assertGreater(np.max(np.abs(frames[280] - frames[0])), 20)


if __name__ == '__main__':
    unittest.main()
