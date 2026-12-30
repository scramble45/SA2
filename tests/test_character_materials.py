"""Check original hair textures, material order and strand direction."""
from pathlib import Path
from struct import unpack
import sys
from tempfile import TemporaryDirectory
import unittest

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import ak47, character_materials as materials


class HairMaterials(unittest.TestCase):
    def test_strand_tilt(self):
        y, x = np.indices((64, 64))
        for slope in (-.5, 0., .5):
            bands = 128 + 110 * np.sin((x - slope*y) * .45)
            source = Image.fromarray(bands.astype('u1')).convert('RGBA')
            tilt = np.asarray(materials.strand_tilt(source, (32, 32))) / 127.5 - 1
            np.testing.assert_allclose(tilt[4:-4, 4:-4], slope, atol=.04)

    def test_hair_cards(self):
        with TemporaryDirectory() as tmp, ak47.source() as source:
            root = Path(tmp)
            materials.hair_materials(source, root)
            for key in materials.sidearms.FAMILIES:
                with self.subTest(key=key):
                    path = root / 'hair' / (key + '.bin')
                    if key in ('m_blue01', 'm_red02'):
                        self.assertFalse(path.exists())
                        continue
                    names = list(materials.texture_order(source, key))
                    with path.open('rb') as file:
                        self.assertEqual(unpack('<4sI', file.read(8)), (b'HR01', 2))
                        for layer in ('01', '00'):
                            index, w, h = unpack('<3I', file.read(12))
                            self.assertIn('Hair' + layer, names[index].replace('_', ''))
                            data = np.frombuffer(file.read(w*h*4), 'u1').reshape(h, w, 4)
                            self.assertGreater(data[:, :, 2].std(), 1.)
                            self.assertGreater(data[:, :, 3].max(), 0)
                        self.assertEqual(file.read(), b'')


if __name__ == '__main__':
    unittest.main()
