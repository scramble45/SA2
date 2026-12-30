"""Verify the original AK47 geometry and synchronized first-person clips."""
from collections import Counter
from pathlib import Path
from tempfile import TemporaryDirectory
import sys
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.ak47 import build, hand_rigs, source


class AK47(unittest.TestCase):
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
