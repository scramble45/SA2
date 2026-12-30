"""Check the original revolver's imported sounds, timings and spread."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import loadout_audio as audio
import models


class Magnum(unittest.TestCase):
    def test_weapon(self):
        weapon = models.Package(next(models.SOURCE.rglob('SA2Weapon_Magnum.upk')))
        spec = audio.settings(weapon, 16)
        self.assertEqual((spec['magazine'], spec['capacity']), (8, 48))
        self.assertEqual((spec['range'], spec['damage'][0]), (5970, 100))
        self.assertEqual(spec['fire_modes'][0], 'WFT_SemiAutomatic')
        self.assertAlmostEqual(spec['fire'][0]['seconds'], .204)
        self.assertAlmostEqual(spec['equip']['seconds'], .825)
        self.assertEqual(spec['reload'][0], spec['reload'][1])
        action = spec['reload'][0]
        self.assertAlmostEqual(action['seconds'], 2.064, places=5)
        spread = audio.tagged(weapon, 16, 'PerturbData')
        self.assertAlmostEqual(struct.unpack_from('<f', spread['fPerturbIncreaseSpeedFire'], 4)[0], .64)
        self.assertAlmostEqual(spread['fPerturbDecreaseSpeedFire'], 1.96)
        anim = models.Package(next(models.SOURCE.rglob('Anim_PC_FP_Magnum.upk')))
        markers = audio.tagged(anim, 37, 'Notifies', array=True)
        reload, = [n for n in markers if anim.exports[n['Notify']].kind == 'SA2AnimNotify_Reloaded']
        self.assertAlmostEqual(reload['Time'] * action['seconds'] /
                               anim.properties(37)[0]['SequenceLength'], 1.81116, places=5)

    def test_cross_bank_shot(self):
        bank = models.Package(next(models.SOURCE.rglob('sa2_weapon_Magnum.upk')))
        self.assertEqual(set(audio.cue_sources(bank, bank.path(7))), {
            ('sa2_weapon_Magnum', 'SA2_Weapon_PT_magnum_fire_3p_Wav'),
            ('sa2_weapon_anaconda', 'SA2_Weapon_PT_Anaconda_fire_3p_far_Wav')})
        with self.assertRaisesRegex(ValueError, 'Cross-package'):
            audio.cue_waves(bank, bank.path(7))


if __name__ == '__main__':
    unittest.main()
