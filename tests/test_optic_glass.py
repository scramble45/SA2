"""Verify the original lens material inputs, tangent orientation and mask packing."""
from pathlib import Path
from struct import unpack_from
import sys
from tempfile import TemporaryDirectory
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import loadout_audio, models, optic_glass, ui


@unittest.skipUnless(models.SOURCE.is_dir(), 'Requires extracted SA2 client')
class OpticGlass(unittest.TestCase):
    def test_scope_material(self):
        scope = models.Package(next(models.SOURCE.rglob('SR_TRG_Scope.upk')))
        references = {v['ParameterName']: scope.path(v['ParameterValue'])
                      for v in loadout_audio.tagged(scope, 1, 'TextureParameterValues', array=True)}
        self.assertEqual(references['NormalTexture'], 'Parent_Texture.Lens_N')
        self.assertEqual(references['Lens_Out_Diffuse'], 'Parent_Texture.Scope_Mask')

    def test_tangent_and_coating(self):
        with TemporaryDirectory() as folder:
            out = Path(folder)/'optic-glass.bin'
            optic_glass.build(models.SOURCE, out)
            data = out.read_bytes()
        self.assertEqual(unpack_from('<4sII', data), (b'OGL1', 256, 256))
        pixels = np.frombuffer(data, 'u1', offset=12).reshape(256, 256, 4)
        package = models.Package(next(models.SOURCE.rglob('Parent_Texture.upk')))
        normal = np.asarray(ui.texture(package, 'Lens_N'), float)[:, :, :3] / 127.5 - 1
        coating = np.asarray(ui.texture(package, 'Scope_Mask'))
        np.testing.assert_array_equal(pixels[:, :, 2:], coating[:, :, (0, 2)])
        xy = pixels[:, :, :2] / 127.5 - 1
        normal /= np.linalg.norm(normal, axis=2, keepdims=True)
        np.testing.assert_allclose(xy, normal[:, :, :2], atol=1/255 + 1e-6)
        v, u = (np.indices((256, 256)) + .5) / 128 - 1
        radius = np.hypot(u, v)
        radial = (xy[:, :, 0] * u + xy[:, :, 1] * v) / radius
        for r, slope in ((.25, .077), (.5, .155), (.75, .227), (.95, .302)):
            ring = np.abs(radius - r) < .005
            self.assertAlmostEqual(radial[ring].mean(), slope, delta=.003)
        self.assertLess(np.linalg.norm(xy, axis=2).max(), .34)


if __name__ == '__main__':
    unittest.main()
