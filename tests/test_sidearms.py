"""Validate the locally exported SA2 pistol and knife motion against the base meshes."""

import unittest

import numpy as np

if __package__:
    from .test_models import OUT, batches, radii, stream
else:
    from test_models import OUT, batches, radii, stream


CLIPS = {
    'Magnum': [('idle', 31, 10), ('fire', 26, 25/30), ('reload', 66, 65/30), ('select', 23, 22/30)],
    'USP45': [('idle', 33, 320/30), ('fire', 24, 23/30), ('reload', 38, 74/30),
              ('reload1', 46, 3), ('select', 34, 35/30)],
    'Gurkha': [('idle', 71, 28), ('fire', 40, 1.3), ('fire2', 31, 1), ('select', 22, .7)],
}
FAMILIES = ['', 'red-'] + [
    f'characters/{gender}_{team}{n:02d}/'
    for gender, numbers in [('m', range(2, 4)), ('f', range(1, 7))]
    for team in ('red', 'blue') for n in numbers
]


@unittest.skipUnless(any((OUT / w / 'motion.txt').is_file() for w in CLIPS),
                     'Build with python3 tools/sidearms.py first')
class SidearmTests(unittest.TestCase):
    def test_timeline(self):
        for weapon, clips in CLIPS.items():
            rows = [row.split() for row in (OUT / weapon / 'motion.txt').read_text().splitlines()]
            self.assertEqual([row[0] for row in rows], [a for a, n, _ in clips for _ in range(n)])
            values = np.asarray([row[1:] for row in rows], dtype=float)
            self.assertEqual(values.shape, (len(rows), 7))
            self.assertTrue(np.isfinite(values).all())
            times = np.concatenate([np.linspace(0, t, n) for _, n, t in clips])
            np.testing.assert_allclose(values[:, 0], times, atol=1e-6)
            # Attack and reload actions should start at the same grip as the idle pose.
            start = 0
            for action, n, _ in clips:
                if action != 'select':
                    np.testing.assert_allclose(values[start, 1:4], values[0, 1:4], atol=.001)
                    # Magnum reload starts level, with a slight pitch change from idle.
                    tolerance = .17 if (weapon, action) == ('Magnum', 'reload') else .001
                    np.testing.assert_allclose(values[start, 4:], values[0, 4:], atol=tolerance)
                start += n

    def test_weapon_motion(self):
        magnum, = batches('Magnum/weapon')
        revolver = stream('Magnum/weapon', 146, len(magnum))
        np.testing.assert_array_equal(magnum[:, :3], revolver[0])
        prop = magnum[:, 0] < -40
        self.assertTrue(prop.any())
        self.assertGreater(revolver[57:123, prop, 0].max(), -10)
        pistol, = batches('USP45/weapon')
        knife, = batches('Gurkha/weapon')
        self.assertEqual((len(pistol), len(knife)), (16482, 5922))
        xyz = stream('USP45/weapon', 175, len(pistol))
        np.testing.assert_array_equal(pistol[:, :3], xyz[0])
        self.assertTrue(np.isfinite(xyz).all())
        self.assertGreater(np.abs(xyz[33:57] - xyz[0]).max(), 4)
        self.assertGreater(np.abs(xyz[57:95] - xyz[0]).max(), 20)
        # The slide starts retracted on Reload2 and stays forward on Reload1.
        slide = xyz[:, pistol[:, 2] > 5.5, 0].mean(axis=1)
        self.assertLess(slide[57] - slide[0], -3)
        np.testing.assert_allclose(slide[94:141], slide[0], atol=.001)

    def test_hands(self):
        for prefix in FAMILIES:
            n = sum(map(len, batches(prefix + 'arms')))
            for weapon, clips in CLIPS.items():
                with self.subTest(weapon=weapon, family=prefix):
                    rows = sum(count for _, count, _ in clips)
                    xyz = stream(f'{weapon}/{prefix}arms', rows, n)
                    self.assertTrue(np.isfinite(xyz).all())
                    np.testing.assert_allclose(xyz[0], xyz[clips[0][1]-1],
                                               atol=.0022 if weapon == 'Magnum' else .001)
                    self.assertGreater(np.abs(xyz[::8] - xyz[0]).max(), 20)

    def test_body_and_attachment(self):
        weapons = {w: next(batches(w + '/weapon')) for w in CLIPS}
        for prefix in FAMILIES:
            n = sum(map(len, list(batches(prefix + 'soldier'))[:-4]))
            for weapon, mesh in weapons.items():
                with self.subTest(weapon=weapon, family=prefix):
                    xyz = stream(f'{weapon}/{prefix}soldier', 52, n + len(mesh))
                    self.assertTrue(np.isfinite(xyz).all())
                    self.assertGreater(xyz[0, :n, 2].max(), 165)
                    self.assertLess(xyz[21, :n, 2].max(), 135)
                    self.assertGreater(np.abs(xyz[6, :n, 0] - xyz[16, :n, 0]).max(), 60)
                    self.assertGreater(np.abs(xyz[27, :n, 0] - xyz[43, :n, 0]).max(), 60)
                    if weapon == 'Magnum':
                        mesh = mesh.copy()
                        mesh[mesh[:, 0] < -40, :3] = 0
                    for i in (0, 6, 20, 21, 27, 51):
                        np.testing.assert_allclose(radii(xyz[i, n:]), radii(mesh), atol=.0001)


if __name__ == '__main__':
    unittest.main()
