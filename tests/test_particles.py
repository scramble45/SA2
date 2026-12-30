"""Check the converted fire, ash and smoke against the supplied map packages."""
from pathlib import Path
from struct import unpack_from
import sys
from tempfile import TemporaryDirectory
import unittest
from zlib import adler32

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import particles


@unittest.skipUnless((particles.SOURCE / 'Umap').is_dir(), 'Extract the SA2 client first')
class ParticleData(unittest.TestCase):
    def test_light_sections(self):
        directory = particles.SOURCE / 'Umap/Mansion'
        folder = particles.ROOT / 'build/assets/maps/Mansion'
        if not (folder/'warehouse.json').is_file():
            self.skipTest('Export Mansion before checking dynamic light receivers')
        env = particles.Package(next(particles.SOURCE.rglob('Env_FX_01.upk')))
        curves = particles.light_functions(env)
        fx = particles.Package(directory / 'Final_Mansion_FX.umap')
        pos = fx.properties(114)[0]['Location']
        lights = particles.receivers(directory, folder, [(pos, 0, 0)], curves)
        light, = lights
        self.assertEqual(light['index'], 1619)
        self.assertEqual(light['channels'], {'Unnamed_3'})
        self.assertEqual(light['radius'], 250)
        self.assertEqual(len(light['curve']), 14*60)
        self.assertAlmostEqual(light['curve'].max(), 1)
        self.assertAlmostEqual(light['curve'].min(), 0)
        with (folder/'warehouse.bin').open('rb') as mesh:
            for offset, vertices, expected in light['sections']:
                mesh.seek(offset)
                self.assertEqual(adler32(mesh.read(vertices*40)), expected)

    def test_maps(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            particles.build(particles.SOURCE, root)
            env = particles.Package(next(particles.SOURCE.rglob('Env_FX_01.upk')))
            for tex in {i for sheet in particles.MATERIALS.values() for i in sheet}:
                data = (root/'particles'/f'{tex}.rgba').read_bytes()
                image = particles.texture(env, env.exports[tex].name)
                self.assertEqual(unpack_from('<II', data), image.size)
                self.assertEqual(data[8:], image.tobytes())

            tables = list(root.rglob('particles.txt'))
            self.assertEqual(len(tables), 16)
            for path in tables:
                lines = path.read_text().splitlines()
                magic, layers, sprites = lines[0].split()
                self.assertEqual(magic, 'PS01')
                layers, sprites = int(layers), int(sprites)
                # Temporary directory contains no matching geometry, hence no light trailer.
                self.assertEqual(len(lines), layers + sprites + 1)
                for line in lines[1:1+layers]:
                    mat, *refs = map(int, line.split())
                    self.assertEqual(len(refs), 4)
                    self.assertEqual(tuple(v for v in refs if v), particles.MATERIALS[mat])
                if not sprites:
                    self.assertIn(path.parent.name, ('Duo', 'CastleTown'))
                    continue
                data = np.loadtxt(lines[1+layers:])
                self.assertEqual(data.shape, (sprites, 22 + 13*11))
                self.assertTrue(np.isfinite(data).all())
                self.assertTrue((data[:, 17] > 0).all())
                self.assertTrue((data[:, 17] <= data[:, 18] + 1.e-5).all())
                keys = data[:, 22:].reshape(-1, 13, 11)
                self.assertTrue((keys[:, :, :2] >= 0).all())
                self.assertTrue((keys[:, :, 6] < (data[:, 3]*data[:, 4])[:, None]).all())
                if path.parent.name == 'Lobby':
                    # Actor 213 has a scalar Fire-Rate override of 1. The template
                    # maps it into 20 births/s at a half-second lifetime.
                    fire = data[(data[:, 0] == 213) & (data[:, 1] == 24663)]
                    self.assertEqual(len(fire), 20)
                    np.testing.assert_allclose(fire[:, 17], .5)
                    self.assertTrue((fire[:, 2] == 109).all())
                    origin = [-2754.9583, -752.2074, 1171.0322]
                    self.assertLess(np.linalg.norm(fire[:, 8:11] - origin, axis=1).max(), 4)
                elif path == root/'particles.txt':
                    self.assertEqual(set(data[:, 2]), {114})
                elif path.parent.name == 'Mansion':
                    self.assertEqual(len(set(data[:, 0])), 6)


if __name__ == '__main__':
    unittest.main()
