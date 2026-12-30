"""Regression tests for the original Warehouse baked lighting data."""
from collections import Counter
from pathlib import Path
import sys
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from lighting import ART, DEFAULT_MAP, SIZE, LightAtlas, _binding, light_inventory
from level import Package


@unittest.skipUnless((DEFAULT_MAP / (ART + '.umap')).is_file(), 'Extract the SA2 client first')
class WarehouseLighting(unittest.TestCase):
    def test_lights(self):
        records = list(light_inventory(DEFAULT_MAP))
        self.assertEqual(Counter(r['kind'] for r in records), {
            'GeneratedMeshAreaLight': 110, 'PointLight': 118, 'DirectionalLight': 4,
            'DominantDirectionalLight': 1, 'SpotLight': 25, 'HeightFog': 1})
        sun = next(r for r in records if r['kind'] == 'DominantDirectionalLight')
        self.assertEqual(sun['rgb'], (118, 144, 202))
        self.assertEqual(sun['rotation'], (-7968, -728436, 0))

    def test_actor_regions(self):
        package = Package(DEFAULT_MAP / (ART + '.umap'))
        atlas = LightAtlas(DEFAULT_MAP)
        occupied = np.zeros((SIZE, SIZE), dtype=bool)
        shadows = 0
        for i, e in package.exports.items():
            if e.kind != 'StaticMeshActor':
                continue
            props, _ = package.properties(i)
            info = _binding(package, props['StaticMeshComponent'])
            if info is None:
                self.assertNotIn(e.name, atlas.regions)
                continue
            shadows += bool(info[-1])
            origin, extent = atlas.regions[e.name]
            x, y = origin.astype(int) - 1
            region = occupied[y:y+extent+2, x:x+extent+2]
            self.assertEqual(region.shape, (extent+2, extent+2))
            self.assertFalse(region.any())
            region[:] = True
        self.assertEqual(shadows, 304)
        self.assertEqual(int(occupied.sum()), 12715968)
        # The large concrete floor retains its 512px tile, including the border.
        floor = {'source': ART, 'actor': package.exports[2067].name}
        uv = np.array([[0, 0], [1, 1]], dtype='f4')
        mapped = atlas.uv(floor, uv) * SIZE
        np.testing.assert_allclose(mapped[1] - mapped[0], [510, 510])
        neutral = (atlas.uv({'source': 'other', 'actor': floor['actor']}, uv) * SIZE).astype(int)
        self.assertTrue((atlas.pixels[neutral[:, 1], neutral[:, 0]] == 128).all())


if __name__ == '__main__':
    unittest.main()
