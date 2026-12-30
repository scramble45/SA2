"""Validate local Lobby preview geometry, skinning, animation timing and sockets."""

from struct import unpack
import unittest

import numpy as np

if __package__:
    from .test_models import OUT, batches
    from .test_sidearms import FAMILIES
else:
    from test_models import OUT, batches
    from test_sidearms import FAMILIES


PREVIEW = OUT / 'preview'
BODY = np.dtype([('xyz', '<f4', 3), ('joints', 'u1', 4), ('weights', '<f4', 4)])
TIMES = {
    # Male samples and duration in 30ths of a second, then female samples and duration.
    'intro': (241, 240, 241, 240), 'kneel': (56, 55, 56, 55),
    'idle': (77, 76, 68, 70),
    'rifle': (372, 1111, 364, 1088), 'rifleSelect': (46, 45, 45, 46),
    'pistol': (372, 1112, 359, 1112), 'pistolSelect': (46, 45, 45, 46),
    'knife': (317, 946, 68, 70), 'knifeSelect': (43, 42, 51, 50),
}


def skin(body, transforms):
    joints = transforms[body['joints']]
    points = (joints[..., :3] @ body['xyz'][:, None, :, None])[..., 0] + joints[..., 3]
    return (body['weights'][..., None] * points).sum(axis=1)


@unittest.skipUnless((PREVIEW / 'soldier.pose').is_file(), 'Run tools/preview_poses.py first')
class PreviewPoses(unittest.TestCase):
    def test_cinematic_mesh(self):
        parts = list(batches('preview/ak47'))
        self.assertEqual([len(x)//3 for x in parts], [8714, 603, 802, 702])
        xyz = np.concatenate(parts)[:, :3]
        np.testing.assert_allclose(xyz.min(0), [-33.55685, -2.77857, -17.17463], atol=.0001)
        np.testing.assert_allclose(xyz.max(0), [54.49869, 4.29948, 9.49864], atol=.0001)

    def test_lobby_poses(self):
        for prefix in FAMILIES:
            name = prefix + 'soldier'
            female = '/f_' in prefix
            with self.subTest(model=name), (PREVIEW / (name + '.pose')).open('rb') as f:
                bones = (PREVIEW / (name + '.bones')).read_text().splitlines()
                magic, n, count, clips = unpack('<4sIII', f.read(16))
                self.assertEqual(magic, b'PSE1')
                self.assertEqual(n, sum(map(len, list(batches(name))[:-4])))
                self.assertEqual(count, 118 if female else 82)
                self.assertEqual(count, len(bones))
                self.assertEqual(len(set(bones)), count)
                self.assertEqual(bones[-1], 'WeaponPoint')
                self.assertIn('W_Helper', bones)
                body = np.fromfile(f, BODY, n)
                self.assertLess(body['joints'].max(), count-1)
                self.assertTrue(np.isfinite(body['xyz']).all())
                self.assertGreaterEqual(body['weights'].min(), 0.)
                np.testing.assert_allclose(body['weights'].sum(axis=1), 1., atol=1e-6)
                self.assertEqual(clips, len(TIMES))
                animations = {}
                for _ in range(clips):
                    key, frames, seconds = unpack('<16sIf', f.read(24))
                    key = key.rstrip(b'\0').decode('ascii')
                    expected, length = TIMES[key][2:] if female else TIMES[key][:2]
                    self.assertEqual(frames, expected)
                    self.assertAlmostEqual(seconds, length/30, delta=.00001)
                    rows = np.fromfile(f, '<f4', frames*count*12).reshape(frames, count, 3, 4)
                    self.assertTrue(np.isfinite(rows).all())
                    np.testing.assert_allclose(np.linalg.det(rows[:, -1, :, :3]), 1., atol=1e-5)
                    np.testing.assert_allclose(np.linalg.det(rows[0, :-1, :, :3]), -1., atol=1e-5)
                    animations[key] = rows
                self.assertEqual(f.read(), b'')
                self.assertEqual(set(animations), set(TIMES))
                idle = skin(body, animations['idle'][0])
                self.assertTrue(165 < idle[:, 2].max() < 200)
                self.assertLess(abs(idle[:, 2].min()), 3.)
                kneel = animations['kneel']
                pose = skin(body, kneel[15])
                self.assertTrue(115 < pose[:, 2].max() < 145)
                self.assertLess(abs(pose[:, 2].min()), 5.)
                self.assertGreater(kneel[15, -1, 0, 0], .98)
                # Recover the fixed recentering matrix from a sample and check
                # the complete body and gun remain locked to the intro tracks.
                original = animations['intro'][185:]
                align = kneel[15, -1, :, :3] @ original[15, -1, :, :3].T
                offset = kneel[15, -1, :, 3] - align @ original[15, -1, :, 3]
                mapped = align @ original
                mapped[..., 3] += offset
                np.testing.assert_allclose(mapped, kneel, atol=.001)
                for key in ('idle', 'rifle', 'pistol', 'knife'):
                    positions = animations[key][:, -1, :, 3]
                    self.assertLess(np.linalg.norm(positions[0]-positions[-1]), .2)
                    self.assertGreater(np.ptp(positions, axis=0).max(), .5)


if __name__ == '__main__':
    unittest.main()
