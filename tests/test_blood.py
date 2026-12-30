"""Regression checks against supplied SA2 material and particle exports."""
import contextlib
import io
from pathlib import Path
import struct
import sys
import tempfile
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
import blood


@unittest.skipUnless((blood.GAME/'Script/SA2Game.u').is_file(), 'Extract the client first')
class Blood(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(folder.cleanup)
        cls.root = Path(folder.name)
        with contextlib.redirect_stdout(io.StringIO()):
            cls.report = blood.build(blood.GAME, cls.root)

    def image(self, name):
        data = (self.root/(name+'.rgba')).read_bytes()
        w, h = struct.unpack_from('<II', data)
        self.assertEqual(len(data), 8+w*h*4)
        return np.frombuffer(data, 'u1', offset=8).reshape(h, w, 4)

    def test_decal_sources(self):
        d = self.report['world']
        self.assertEqual([d[f'wall{i}']['export'] for i in range(4)], [2738, 2739, 2737, 2740])
        self.assertEqual(d['floor'], d['wall1'])
        np.testing.assert_array_equal(self.image('floor'), self.image('wall1'))
        self.assertEqual(d['body']['curves']['Fade']['cycle'], 10)
        self.assertEqual(d['floor']['curves']['Fade']['cycle'], 5)
        np.testing.assert_allclose(d['floor']['curves']['Fade']['points'], [(0, 1), (.7, 1), (1, 0)])
        for name in d:
            img = self.image(name)
            self.assertTrue((img[:, :, 3] > 120).any())
            self.assertLess(img[0, :, 3].max(), 4)
        reveal = self.image('reveal')
        self.assertEqual(reveal[0, 0, 3], 0)
        self.assertEqual(reveal[-1, 0, 3], 255)

    def test_hud(self):
        timeline = self.report['pvp']
        self.assertEqual(self.image('direction').shape, (112, 255, 4))
        self.assertEqual(timeline['fps'], 30)
        self.assertEqual(len(timeline['frames']), 71)
        self.assertAlmostEqual(timeline['frames'][0][0], 1.134, places=4)
        self.assertEqual(timeline['frames'][11], [1, 1])
        self.assertEqual(timeline['frames'][40], [1, .5])
        self.assertEqual(timeline['frames'][69], [1, 0])
        for key, record in self.report['scenario'].items():
            self.assertEqual(self.image(key).shape, (1024, 1024, 4))
            self.assertAlmostEqual(record['curves']['Opacity']['cycle'], .7)

    def test_impact(self):
        d = self.report['emitters']
        self.assertEqual(len(d), 7)
        self.assertEqual(d[21103]['columns'], 2)
        self.assertEqual(d[21103]['rows'], 2)
        self.assertEqual(d[21103]['interpolation'], 'PSUVIM_Random')
        self.assertEqual(d[21105]['burst'][0]['Count'], 10)
        self.assertEqual(d[21105]['rate']['Constant'], 50)
        self.assertNotIn('StartVelocity', d[21101])
        for name in ('hit', 'head', 'dot', 'streak', 'spot', 'spray'):
            a = self.image(name)[:, :, 3]
            self.assertEqual(a.max(), 255)
            self.assertEqual(a.min(), 0)
        a = self.image('spray')[:, :, 3].reshape(2, 256, 2, 256)
        self.assertTrue((a.max(axis=(1, 3)) > 0).all())


if __name__ == '__main__':
    unittest.main()
