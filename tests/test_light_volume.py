import re
import sys
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from light_volume import DEFAULT_MAP, LOCAL_LIGHT, Package, SAMPLE, actor_source, extract, samples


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
        self.assertAlmostEqual(props['MinTimeBetweenFullUpdates'], .2)
        self.assertEqual(engine.properties(5499)[0]['NumVolumeVisibilitySamples'], 1)
        from blood import structs
        defaults = engine.properties(8427)[0]
        self.assertTrue(defaults['bAllowCompositingIntoDLE'])
        self.assertTrue(structs(engine, 8427, defaults['LightingChannels'])['CompositeDynamic'])

    def test_local_lights(self):
        self.assertEqual(LOCAL_LIGHT.size, 56)
        env = Package(DEFAULT_MAP/'Final_WareHouse_ArtEnv.umap')
        self.assertIsNone(actor_source(env, 375))  # CompositeDynamic disabled
        point = actor_source(env, 377)
        self.assertEqual(point[7:], (10, 0, 0, 0, 1, -2, 1))
        np.testing.assert_allclose(point[3:6], [.143297, .428446, .240818], atol=1e-6)
        self.assertFalse(actor_source(env, 629)[-1])
        spot = actor_source(env, 630)
        np.testing.assert_allclose(spot[8:], [0, 0, -1, .642788, .5, 1], atol=1e-6)
        for directory, expected in [('WareHouse', 28), ('MGarden', 16), ('Salvatore', 176)]:
            sources = []
            extract(DEFAULT_MAP.parent/directory, sources)
            self.assertEqual(len(sources), expected)
            for light in sources:
                self.assertGreater(light[6], 0)
                self.assertGreaterEqual(light[11], light[12])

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
