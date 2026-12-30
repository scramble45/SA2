"""Check multiplayer archetypes against the supplied original packages."""
import sys
from pathlib import Path
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.weapon_catalog import catalog


class WeaponCatalog(unittest.TestCase):
    def test_archetypes(self):
        rows = list(catalog())
        self.assertEqual(len(rows), 78)
        self.assertEqual(len({row['package'] for row in rows}), 33)
        self.assertEqual(sum(row['bot'] for row in rows), 12)
        by_name = {row['name']: row for row in rows}
        self.assertEqual(len(by_name), len(rows))
        ak = by_name['SA2WeapRifle_AK47']
        self.assertFalse(ak['bot'])
        self.assertTrue(by_name['SA2WeapRifle_AK47_AIBOT']['bot'])
        self.assertEqual((ak['MaxMagazineSize'], ak['MaxAmmoCount']), (30, 180))
        self.assertEqual(ak['InstantHitDamage'][0], 85)
        self.assertAlmostEqual(ak['FireAnimData'][0]['Duration'], .12001)
        self.assertEqual(ak['FireAnimData'][0]['ArmAnimName'], 'FP_Fire_AK')
        self.assertAlmostEqual(ak['ReloadAnimData'][1]['Duration'], 3.024, places=6)
        self.assertNotIn('FireModeTypes', ak)
        self.assertEqual(by_name['SA2WeapPistol_USP45']['FireModeTypes'][0], 'WFT_SemiAutomatic')
        self.assertNotIn('InstantHitDamage', by_name['SA2WeapGrenade_G400'])
        self.assertEqual(len(by_name['SA2WeapMelee_Gurkha']['ProcessIntantFireTimes']), 2)


if __name__ == '__main__':
    unittest.main()
