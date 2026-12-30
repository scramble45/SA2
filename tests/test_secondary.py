"""Check original Special 1 data and all third-person Gurkha attack streams."""

import json
import subprocess
import sys
import unittest

import numpy as np

if __package__:
    from .test_models import OUT, batches, radii, stream
    from .test_sidearms import FAMILIES
else:
    from test_models import OUT, batches, radii, stream
    from test_sidearms import FAMILIES


ROOT = OUT.parents[1]


@unittest.skipUnless((ROOT / 'work/SuddenAttack2/SA2Game/Script/SA2Game.u').is_file(),
                     'Extract the supplied SA2Game packages first')
class SecondaryEvidence(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.evidence = json.loads(subprocess.check_output(
            [sys.executable, str(ROOT / 'tools/secondary.py'), '--inspect']))
        cls.weapons = {w['name']: w for w in cls.evidence['weapons']}

    def test_stock_firearms(self):
        self.assertEqual(self.evidence['controls']['binding'], 'KeyCombat4')
        self.assertIn('특수기능1', self.evidence['controls']['labels'])
        pistol = self.weapons['SA2WeapPistol_USP45']
        self.assertEqual(pistol['ZoomedFireMode'], [])
        self.assertEqual(pistol['FiringStatesArray'][1], 'None')
        self.assertEqual(pistol['profiles'], [])
        rifle = self.weapons['SA2WeapRifle_M4A1']
        self.assertNotIn('Sight', rifle)
        self.assertEqual(rifle['ZoomedFireMode'][1], 'eZoomMode_PrecisionSight')
        self.assertEqual(rifle['fire'][1], {'sequence': 'None', 'duration': 0.})
        parts = self.evidence['m4_parts']
        self.assertEqual(set(parts['stock']), {'Body1', 'Body2', 'Barrel', 'Magazine'})
        for part in parts['stock'].values():
            self.assertNotIn('Crosshair_Socket', part['sockets'])
            self.assertNotIn('DotSight_socket', part['sockets'])

    def test_pistol_aim_modes(self):
        pistols = {k: v for k, v in self.weapons.items() if k.startswith('SA2WeapPistol_')}
        self.assertEqual(len(pistols), 12)
        for name, weapon in pistols.items():
            with self.subTest(name=name):
                self.assertEqual(weapon['ZoomedFireMode'], [])
                self.assertEqual(weapon['profiles'], [])
                self.assertIsNone(weapon.get('Sight'))

    def test_variants(self):
        parts = self.evidence['m4_parts']
        self.assertEqual(parts['override'], ['PartType_Sight'])
        self.assertTrue(parts['rail'].endswith('_Rail_L0_Flip'))
        self.assertEqual(len(parts['optic_sockets']), 5)
        for socket in parts['optic_sockets']:
            self.assertEqual(socket['SocketName'], 'Crosshair_Socket')
        self.assertTrue(self.weapons['SA2WeapRifle_M4A1C']['Sight'].endswith('Sight_000'))
        self.assertEqual(self.weapons['SA2WeapSniper_TRG21']['ZoomedTargetFOV'], [20, 7])
        self.assertEqual(self.weapons['SA2WeapSniper_PSG1']['ZoomedTargetFOV'], [20])
        self.assertEqual(len(self.weapons), 70)

    def test_gurkha(self):
        knife = self.weapons['SA2WeapMelee_Gurkha']
        self.assertEqual(knife['WeaponFireTypes'], ['EWFT_Custom'] * 2)
        self.assertEqual(knife['fire'][1]['sequence'], 'FP_Fire2_Gurkha')
        self.assertAlmostEqual(knife['fire'][1]['duration'], 1.08)
        self.assertAlmostEqual(self.evidence['gurkha']['contact'][1], .45)
        for gender in ('Male', 'Female'):
            clips = self.evidence['body_clips'][gender]
            self.assertEqual([c['samples'] for c in clips], [20, 20, 16, 16])
            self.assertEqual([c['state'] for c in clips], ['EAStateStand', 'EAStateCrouched'] * 2)
            self.assertEqual(clips[2]['sequence'], 'ADD_W_Fire2_GurkhaKN')


@unittest.skipUnless((OUT / 'secondary/soldier.frames').exists(), 'Run tools/secondary.py first')
class SecondaryPoses(unittest.TestCase):
    def test_attack_poses(self):
        knife, = batches('Gurkha/weapon')
        for prefix in FAMILIES:
            with self.subTest(family=prefix):
                count = sum(map(len, list(batches(prefix + 'soldier'))[:-4]))
                frames = stream('secondary/' + prefix + 'soldier', 72, count + len(knife))
                self.assertTrue(np.isfinite(frames).all())
                for start, end in ((0, 20), (20, 40), (40, 56), (56, 72)):
                    clip = frames[start:end]
                    height = clip[:, :count, 2].max()
                    if start in (20, 56):
                        self.assertLess(height, 145)
                    else:
                        self.assertGreater(height, 165)
                    self.assertGreater(np.ptp(clip[:, count:, 0].mean(axis=1)), 75)
                    for idx in (0, 6, 7, -1):
                        np.testing.assert_allclose(radii(clip[idx, count:]), radii(knife), atol=.0001)


if __name__ == '__main__':
    unittest.main()
