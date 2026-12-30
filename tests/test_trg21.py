"""Check the stock sniper rig and settings against the supplied game packages."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
import ak47
import loadout_audio
import models
import trg21


class Sniper(unittest.TestCase):
    def test_archetype(self):
        weapon = models.Package(next(models.SOURCE.rglob('SA2Weapon_TRG21.upk')))
        settings = loadout_audio.settings(weapon, 117)
        self.assertEqual(settings['fire_modes'], ['WFT_Manual', 'WFT_None'])
        self.assertEqual((settings['magazine'], settings['capacity']), (5, 30))
        self.assertEqual((settings['range'], settings['damage'][0]), (9870, 320))
        self.assertAlmostEqual(settings['fire'][0]['seconds'], 1.21, places=5)
        anim = models.Package(next(models.SOURCE.rglob('Anim_PC_FP_TRG21.upk')))
        for index, action in zip((56, 51), settings['reload']):
            props = anim.properties(index)[0]
            self.assertEqual(props['SequenceName'], action['sequence'])
            marker, = [n for n in loadout_audio.tagged(anim, index, 'Notifies', array=True)
                       if anim.exports[n['Notify']].kind == 'SA2AnimNotify_Reloaded']
            self.assertAlmostEqual(marker['Time'] * action['seconds']/props['SequenceLength'], 2.862, places=5)

    def test_rig(self):
        with tempfile.TemporaryDirectory() as tmp, ak47.source() as archive:
            out = Path(tmp)
            trg21.build(archive, out)
            rows = (out/'motion.txt').read_text().splitlines()
            self.assertEqual(len(rows), 599)
            self.assertEqual({r.split()[0] for r in rows}, {clip[0] for clip in trg21.CLIPS})
            ids = np.fromfile(out/'joints.bin', 'u1')
            self.assertEqual((len(ids), set(ids)), (31218, {3, 5, 7, 9}))
            for name, count in [('hands', 89), ('joints', 10)]:
                frames = np.fromfile(out/(name+'.frames'), '<f4').reshape(599, count, 3, 4)
                self.assertTrue(np.isfinite(frames).all())
            self.assertEqual(struct.unpack('<II', (out/'scope.rgba').read_bytes()[:8]), (2048, 1024))


if __name__ == '__main__':
    unittest.main()
