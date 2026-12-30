"""Validate player firearm conversions directly from the supplied game packages."""
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
import wave

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import ak47, models, primaries


class Primaries(unittest.TestCase):
    def vertices(self, path):
        total = 0
        with path.open('rb') as stream:
            while header := stream.read(models.BATCH.size):
                count, width, height = models.BATCH.unpack(header)
                stream.seek(width * height * 3, 1)
                data = np.fromfile(stream, '<f4', count * 8).reshape(count, 8)
                self.assertTrue(np.isfinite(data).all())
                self.assertEqual(count % 3, 0)
                total += count
        self.assertGreater(total, 0)
        return total

    def test_primary_rigs(self):
        # Wire ID order, clip frame counts, joint table sizes and first-person vertex counts.
        expected = {
            'AK103': (729, 7, 34071), 'Dragunov': (814, 9, 50163), 'Famas': (701, 6, 25746),
            'KSG12': (594, 6, 32172), 'M249': (794, 20, 44220), 'M870': (606, 11, 30087),
            'P90': (746, 6, 29859), 'PSG1': (814, 8, 32298), 'SSG69': (814, 10, 34935),
            'WinchesterM73': (760, 8, 29988), 'RPG7': (836, 6, 25749),
        }
        self.assertEqual(list(primaries.WEAPONS), list(expected))
        with TemporaryDirectory() as folder, ak47.source() as archive:
            target = Path(folder)
            primaries.build(archive, target)
            for name, (frames, joints, count) in expected.items():
                with self.subTest(name=name):
                    out = target / name
                    motion = (out/'motion.txt').read_text().splitlines()
                    self.assertEqual(len(motion), frames)
                    actions = {'idle', 'select', 'fire', 'postfire', 'reload', 'reload1',
                               'bk', 'hold', 'go', 'ok', 'no'}
                    sounds = {'shot', 'near', 'equip', 'reload', 'empty-reload'}
                    if name in ('M870', 'KSG12'):
                        actions.update(('prereload', 'postreload'))
                        sounds.update(('prereload', 'postreload'))
                    if name == 'RPG7':
                        self.vertices(out/'projectile.bin')
                    else:
                        sounds.update(('dry', 'far'))
                    self.assertEqual({row.split()[0] for row in motion}, actions)
                    self.assertEqual(self.vertices(out/'weapon.bin'), count)
                    self.assertLessEqual(self.vertices(out/'held.bin'), count)
                    indices = np.fromfile(out/'joints.bin', 'u1')
                    self.assertEqual(len(indices), count)
                    self.assertLess(indices.max(), joints)
                    for key, size in [('hands', 89), ('joints', joints)]:
                        pose = np.fromfile(out/(key+'.frames'), '<f4').reshape(frames, size, 3, 4)
                        self.assertTrue(np.isfinite(pose).all())
                        self.assertGreater(np.ptp(pose[..., 3], axis=0).max(), 1)
                    self.assertEqual((out/'icon.rgba').stat().st_size, 8 + 256*128*4)
                    self.assertLessEqual(sounds, {wav.stem for wav in out.glob('*.wav')})
                    for wav in out.glob('*.wav'):
                        with wave.open(str(wav)) as clip:
                            self.assertEqual((clip.getframerate(), clip.getnchannels(), clip.getsampwidth()),
                                             (44100, 2, 2))
                            self.assertTrue(np.frombuffer(clip.readframes(clip.getnframes()), '<i2').any(), wav)


if __name__ == '__main__':
    unittest.main()
