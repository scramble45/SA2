"""Verify the original AK47 geometry and synchronized first-person clips."""
from collections import Counter
from pathlib import Path
from tempfile import TemporaryDirectory
import sys
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.ak47 import build, hand_rigs, source
from tools import g400


class AK47(unittest.TestCase):
    def test_m16(self):
        with TemporaryDirectory() as folder, source() as archive:
            out = Path(folder)
            build(archive, out, 'M16')
            actions = [line.split()[0] for line in (out / 'motion.txt').read_text().splitlines()]
            self.assertEqual(Counter(actions), dict(idle=241, fire=11, reload=110, reload1=103,
                                                    select=34, postfire=60))
            ids = np.fromfile(out / 'joints.bin', 'u1')
            self.assertEqual(len(ids), 9907 * 3)
            self.assertEqual(set(ids), {1, 2, 4})
            for name, count in [('hands', 89), ('joints', 5)]:
                data = np.fromfile(out / (name + '.frames'), '<f4').reshape(len(actions), count, 3, 4)
                self.assertTrue(np.isfinite(data).all())
                self.assertTrue(np.allclose(np.linalg.det(data[..., :3]), 1, atol=.001))

    def test_g400(self):
        with TemporaryDirectory() as folder, source() as archive:
            out = Path(folder)
            g400.build(archive, out)
            actions = [line.split()[0] for line in (out / 'motion.txt').read_text().splitlines()]
            self.assertEqual(Counter(actions), dict(select=19, idle=301, pull=26, held=11, throw=17))
            hands = np.fromfile(out / 'hands.frames', '<f4').reshape(374, 89, 3, 4)
            self.assertTrue(np.isfinite(hands).all())
            ids = np.fromfile(out / 'joints.bin', 'u1')
            self.assertEqual(len(ids), 6834)
            self.assertEqual(set(ids), {1, 3, 4, 6, 7, 8})
            m = np.fromfile(out / 'joints.frames', '<f4').reshape(374, 9, 3, 4)
            self.assertTrue(np.allclose(m[:, 8], (128*m[:, 6] + 127*m[:, 7])/255, atol=1e-5))
            # The clip moves the pin away and parks it offscreen after extraction.
            pull = m[np.array(actions) == 'pull']
            self.assertLess(np.linalg.norm(pull[0, 3, :, 3]), 1)
            self.assertGreater(np.linalg.norm(pull[-1, 3, :, 3]), 5000)
            self.assertTrue(np.allclose(hands[18], hands[19], atol=.001))

    def test_conversion(self):
        with TemporaryDirectory() as folder, source() as archive:
            out = Path(folder)
            build(archive, out)
            hand_rigs(archive, out)
            self.assertEqual(len(list(out.glob('*.rig'))), 18)
            actions = [line.split()[0] for line in (out / 'motion.txt').read_text().splitlines()]
            self.assertEqual(Counter(actions), dict(idle=25, fire=11, reload=51, reload1=51, select=35))
            self.assertEqual((out / 'joints.bin').stat().st_size, 10223 * 3)
            hands = (out / 'hands.txt').read_text().splitlines()
            self.assertEqual(len(set(hands)), 89)
            for name, count in [('hands', 89), ('joints', 13)]:
                data = np.fromfile(out / (name + '.frames'), '<f4').reshape(len(actions), count, 3, 4)
                self.assertTrue(np.allclose(np.linalg.det(data[..., :3]), 1, atol=.001))
            for joint in (3, 4):
                self.assertGreater(np.ptp(data[:, joint, 2, 3]), 60)


if __name__ == '__main__':
    unittest.main()
