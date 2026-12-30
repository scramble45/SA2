import re
import sys
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from light_volume import DEFAULT_MAP, Package, SAMPLE, extract, samples


@unittest.skipUnless(DEFAULT_MAP.is_dir(), 'Requires extracted SA2 client')
class LightVolumes(unittest.TestCase):
    def test_pawn_environment(self):
        from scripts import DEFAULT_PACKAGE
        game = Package(DEFAULT_PACKAGE)
        engine = Package(DEFAULT_PACKAGE.with_name('Engine.u'))
        self.assertEqual(game.properties(4716)[0]['LightEnvironment'], 12438)
        props = game.properties(12438)[0]
        self.assertTrue(props['bSynthesizeSHLight'])
        self.assertTrue(props['bIsCharacterLightEnvironment'])
        self.assertFalse(props['bUseBooleanEnvironmentShadowing'])
        self.assertTrue(engine.properties(5499)[0]['bSynthesizeDirectionalLight'])

    def test_map_character_factors(self):
        from scripts import DEFAULT_PACKAGE
        keys = [f'Character{state}Indirect{field}' for state in ('Lit', 'Shadowed')
                for field in ('Brightness', 'ContrastFactor')]
        defaults = Package(DEFAULT_PACKAGE.with_name('Engine.u')).properties(10421)[0]
        header = (Path(__file__).resolve().parents[1]/'client/light_volume.hpp').read_text()
        rows = dict(re.findall(r'\{"(\w+)", \{([0-9., f]+)\}\}', header))
        self.assertEqual(len(rows), 16)
        for path in DEFAULT_MAP.parent.glob('*/*_P.umap'):
            pkg = Package(path)
            idx, = [i for i, e in pkg.exports.items() if e.kind == 'WorldInfo']
            props = pkg.properties(idx)[0]
            actual = [float(v.strip().rstrip('f')) for v in rows.pop(path.parent.name).split(',')]
            np.testing.assert_allclose(actual, [props.get(k, defaults[k]) for k in keys])
        self.assertFalse(rows)

    def test_warehouse(self):
        data, sun = extract(DEFAULT_MAP)
        self.assertEqual(SAMPLE.itemsize, 33)
        self.assertEqual(len(data), 2965)
        np.testing.assert_allclose(sun, (np.array([118, 144, 202]) / 255) ** 2.2)
        np.testing.assert_allclose(data[0]['position'], [844.56854, -46.84428, 1292.0005])
        self.assertEqual(data[0]['shadow'], 1)
        self.assertEqual(data[0]['colors'][2].tolist(), [184, 202, 211, 128])
        self.assertTrue(np.allclose(data['radius'], 200 * 2**.5))

    def test_corrupt_volume(self):
        p = Package(DEFAULT_MAP/'Final_WareHouse_ArtData.umap')
        e = p.exports[640]
        src = bytearray(p.data[e.offset:e.offset+e.size])
        self.assertIsNone(samples(src[:-1]))
        src[-74] = 2
        with self.assertRaises(ValueError):
            samples(src)

    def test_night(self):
        data, sun = extract(DEFAULT_MAP.parent/'Salvatore')
        self.assertEqual(len(data), 2883)
        self.assertGreater(sun[2], sun[0])
        self.assertGreater(len(np.unique(data['radius'])), 1)


if __name__ == '__main__':
    unittest.main()
