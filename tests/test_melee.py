"""Check each melee rig against the original blade, skeleton and attack clips."""
from pathlib import Path
import sys
import unittest
import wave

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import ak47
import level
import melee
import models
import sidearms

ASSETS = models.ROOT / 'build/assets'
EXPECTED = {'CombatKnife': (298, 8952), 'TigerStripe': (305, 13680), 'Axe': (321, 5058)}


class Melee(unittest.TestCase):
    def test_motion(self):
        with ak47.source() as archive:
            for weapon, (samples, vertices) in EXPECTED.items():
                with self.subTest(weapon=weapon):
                    root = ASSETS / 'melee' / weapon
                    source, mesh, *_ = melee.MELEE[weapon]
                    table = models.chunks(archive.read('- weapons and components/' + mesh + '_000_L0.psk'))
                    bones = models.skeleton(table)
                    joint = list(bones['f0']).index(b'Bone001')
                    bind_r, bind_t = models.bind_pose(bones)
                    pkg = models.Package(next(models.SOURCE.rglob(f'Anim_PC_FP_{source}.upk')))
                    self.assertEqual((root / 'joints.bin').read_bytes(), bytes([1]) * vertices)
                    frames = np.loadtxt(root / 'motion.txt', dtype=str)
                    self.assertEqual(frames.shape, (samples, 8))
                    hands = np.fromfile(root / 'hands.frames', '<f4').reshape(samples, 89, 3, 4)
                    self.assertTrue(np.isfinite(hands).all())
                    self.assertGreater(np.ptp(hands[..., 3], axis=0).max(), 10)
                    rig = np.fromfile(root / 'joints.frames', '<f4').reshape(samples, 2, 3, 4)
                    self.assertLess(abs(rig[:, 1] - np.eye(3, 4)).max(), .0001)
                    for action, name, gun, _, stride in melee.clips(pkg, weapon == 'Axe'):
                        seconds, r, t, _ = sidearms.sample_tracks(pkg, gun, name, bones, stride)
                        rows = frames[frames[:, 0] == action, 1:].astype(float)
                        np.testing.assert_allclose(rows[:, 0], np.linspace(0, seconds, len(r)), atol=1e-6)
                        # Replay the client's yaw, negative pitch and positive roll.
                        transforms = np.array([level.matrix(dict(
                            location=row[1:4], rotation=row[4:] * [1, 1, -1] * (65536 / 360),
                            pre_pivot=(0, 0, 0), scale=(1, 1, 1))) for row in rows])
                        mirror = sidearms.MIRROR
                        actual = transforms[:, :, :3] @ mirror @ bind_r[joint] @ mirror
                        np.testing.assert_allclose(actual, r[:, joint], atol=1e-5)
                        point = transforms[:, :, :3] @ mirror @ bind_t[joint] + transforms[:, :, 3]
                        np.testing.assert_allclose(point, t[:, joint], atol=1e-5)

    def test_effects(self):
        for weapon in EXPECTED:
            with self.subTest(weapon=weapon):
                for base, size in [('kill-' + weapon, (112, 40)),
                                   ('inventory/weapon-' + weapon.lower(), (256, 128))]:
                    with (ASSETS / (base + '.rgba')).open('rb') as f:
                        self.assertEqual(tuple(np.fromfile(f, '<u4', 2)), size)
                        self.assertGreater(sum(f.read()[3::4]), 0)
                keys = ['equip', 'slash1', 'stab1', 'sa1-slash', 'sa1-stab']
                if weapon != 'TigerStripe':
                    keys += ['slash2', 'slash3', 'stab2']
                for key in keys:
                    with wave.open(str(ASSETS / 'melee' / weapon / (key + '.wav'))) as f:
                        self.assertEqual((f.getframerate(), f.getnchannels(), f.getsampwidth()), (44100, 2, 2))
                        self.assertTrue(any(f.readframes(f.getnframes())))


if __name__ == '__main__':
    unittest.main()
