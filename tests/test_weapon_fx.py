"""Verify weapon effects against the supplied first-person archetypes and material graph."""
from pathlib import Path
from tempfile import TemporaryDirectory
import sys
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import weapon_fx as wf

fx = wf.fx


@unittest.skipUnless((fx.SOURCE/'FX').is_dir(), 'Extract SA2 content first')
class WeaponFXTest(unittest.TestCase):
    def test_sources(self):
        wp = fx.Package(fx.SOURCE/'FX/Weapon_FX/Weapon_FX_01.upk')
        env = fx.Package(fx.SOURCE/'FX/Env_FX/Env_FX_01.upk')
        for name, index, system in [('M4A1', 127, 21550), ('AK47', 134, 21550), ('AK47', 136, 21551), ('USP45', 25, 21557)]:
            pkg = fx.Package(fx.SOURCE/f'Archetypes/AT_Original/Weapons/SA2Weapon_{name}.upk')
            props = pkg.properties(index)[0]
            self.assertEqual(pkg.path(props['MuzzleFlashPSCTemplate']), wp.path(system))
            if name == 'AK47':
                self.assertEqual(pkg.path(props['ShellEjectPSCTemplate']), wp.path(system + 16))
            ref = props['MuzzleFlashLightArchetype']
            obj = pkg.exports[ref]
            shift = pkg.tags(obj.offset + 8, obj.offset + obj.size)[0]['TimeShift']
            keys = fx.structs(pkg, ref, shift, True)
            np.testing.assert_allclose([k['StartTime'] for k in keys], [0, .1])
            self.assertEqual([k['Radius'] for k in keys], [200, 180])
            self.assertEqual([k['Brightness'] for k in keys], [.5, 1])
            self.assertEqual([k['LightColor'][0] for k in keys], [255, 222])
        for material, sheet in wf.TEXTURES.items():
            pkg = env if material < 0 else wp
            prefix = wp.path(material) + '.'
            refs = {pkg.properties(i)[0].get('Texture') for i, e in pkg.exports.items()
                    if 'MaterialExpression' in e.kind and pkg.path(i).startswith(prefix)}
            self.assertIn(sheet, refs)
        self.assertEqual([len(list(wf.bursts(wp, s))) for s in wf.SYSTEMS], [5, 4, 2, 3, 1, 1, 1, 1])

    def test_bursts(self):
        with TemporaryDirectory() as d:
            out = Path(d)
            wf.build(out=out)
            self.assertEqual(len(list(out.glob('*.rgba'))), 9)
            with (out/'bursts.txt').open() as stream:
                self.assertEqual(stream.readline().split(), ['WF01', '8'])
                for point in wf.sockets(fx.SOURCE):
                    self.assertEqual(tuple(map(float, stream.readline().split())), point)
                for idx in wf.SYSTEMS:
                    for variant in range(8):
                        code, n, size = map(int, stream.readline().split())
                        self.assertEqual((code, n), (idx, variant))
                        for _ in range(size):
                            row = np.array(stream.readline().split(), dtype=float)
                            self.assertEqual(len(row), 106)
                            self.assertTrue(np.isfinite(row).all())
                            self.assertIn(int(row[1]), wf.TEXTURES.values())
                            self.assertTrue(0 < row[3] <= 1)
                            frames = row[15:].reshape(13, 7)[:, 6]
                            self.assertTrue(np.all((frames >= 0) & (frames < row[2]**2)))
                self.assertEqual(stream.readline().strip(), 'AK47')
                for point in wf.ak_sockets(fx.SOURCE):
                    self.assertEqual(tuple(map(float, stream.readline().split())), point)
                self.assertFalse(stream.read())


if __name__ == '__main__':
    unittest.main()
