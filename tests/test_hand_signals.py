"""Compare first-person radio banks and radar crops with the supplied packages."""
from pathlib import Path
import sys
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
import hand_signals as hs
import models
import ui

ASSETS = models.ROOT/'build/assets'


class HandSignals(unittest.TestCase):
    def test_banks(self):
        for weapon, expected in zip(('M4A1','AK47','M16','MP5','G400','TRG21','Magnum','USP45','Gurkha','CM901'),
                                    (20, 13, 5, 10, 9, 10, 19, 10, 2, 8)):
            with self.subTest(weapon=weapon):
                pkg = models.Package(next(models.SOURCE.rglob(f'Anim_PC_FP_{weapon}.upk')))
                folder = ASSETS/'signals'/weapon
                rows = (folder/'motion.txt').read_text().splitlines()
                offset = 0
                for key, name, gun, arms, stride in hs.clips(pkg, weapon):
                    props = pkg.properties(gun)[0]
                    self.assertEqual(props['SequenceName'], name)
                    self.assertEqual(pkg.properties(arms)[0]['NumFrames'], props['NumFrames'])
                    count = props['NumFrames']
                    samples = [line.split() for line in rows[offset:offset+count]]
                    self.assertTrue(all(row[0] == key for row in samples))
                    times = np.array([row[1] for row in samples], float)
                    np.testing.assert_allclose(times, np.arange(count)/30, atol=1e-6)
                    offset += count
                self.assertEqual(offset, len(rows))
                hands = np.fromfile(folder/'hands.frames', '<f4').reshape(offset, 89, 3, 4)
                joints = np.fromfile(folder/'joints.frames', '<f4').reshape(offset, expected, 3, 4)
                self.assertTrue(np.isfinite(hands).all() and np.isfinite(joints).all())
                self.assertGreater(np.ptp(hands[..., 3], axis=0).max(), 10)
                self.assertLess(np.abs(joints[:, 1] - np.eye(3, 4)).max(), 1e-4)

    def test_player_icons(self):
        hud = models.Package(next(models.SOURCE.rglob('SA2HUD.upk')))
        radar = ui.Sprites(hud, 'SA2HUD_Radar')
        for suffix, index in zip(('', '-up', '-down', '-dead'), (98, 100, 102, 104)):
            rgba = (ASSETS/f'teammate{suffix}.rgba').read_bytes()[8:]
            self.assertEqual(rgba, radar[index].convert('RGBA').tobytes())

    def test_waves(self):
        hud = models.Package(next(models.SOURCE.rglob('SA2HUD.upk')))
        radar = ui.Sprites(hud, 'SA2HUD_Radar')
        for i, index in enumerate((88, 91, 94)):
            rgba = (ASSETS/f'radio-{i}.rgba').read_bytes()[8:]
            self.assertEqual(rgba[3::4], radar[index].getchannel('A').tobytes())
            self.assertTrue((np.frombuffer(rgba, 'u1').reshape(-1, 4)[:, :3] == 255).all())


if __name__ == '__main__':
    unittest.main()
