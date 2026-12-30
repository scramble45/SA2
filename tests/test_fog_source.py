"""Compare the renderer's supplemental fog parameters against the original levels."""
from pathlib import Path
import re
from struct import unpack_from
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from settings_evidence import Package, props, fog, rgb

GAME = ROOT / 'work/SuddenAttack2/SA2Game'


@unittest.skipUnless((GAME / 'Script/Engine.u').is_file(), 'Extract the SA2 client first')
class FogSource(unittest.TestCase):
    def test_components(self):
        header = (ROOT / 'client/render.hpp').read_text()
        records = re.findall(r'\{"(\w+)", (0x[\da-f]+), ([\d.]+)f?, ([\d.]+)f?, (\d+)\}', header)
        table = {k: (int(c, 16), float(a), float(b), float(t)) for k, c, a, b, t in records}
        engine = Package(GAME / 'Script/Engine.u')
        defaults = {k: props(engine, 'Default__'+k)[1]
                    for k in ('HeightFogComponent', 'ExponentialHeightFogComponent')}
        self.assertEqual(len(records), 16)
        for path in sorted((GAME / 'Content/SA-RE/Umap').iterdir()):
            if not path.is_dir():
                continue
            source, = path.glob('*_Art.umap' if path.name == 'Lobby' else '*_ArtEnv.umap')
            p = Package(source)
            enabled = [defaults[e.kind] | p.properties(i)[0] for i, e in p.exports.items()
                       if e.kind in defaults and p.properties(i)[0].get('bEnabled', True)]
            component, = enabled
            color, gain, other_gain, angle = table.pop(path.name)
            original = fog(p, defaults)
            if original[0] == 1:
                self.assertEqual((color, other_gain, angle), (0, 0, 0))
                self.assertAlmostEqual(gain, component['LightBrightness'])
                self.assertEqual(component['ExtinctionDistance'], 1e6 if path.name == 'StormVill' else 1e8)
            else:
                a, b = 'OppositeLight', 'LightInscattering'
                if path.name == 'Salvatore':
                    a, b = b, a
                self.assertEqual(original[-3:], rgb(component[a+'Color']))
                self.assertEqual(color, int.from_bytes(component[b+'Color'][:3], 'little'))
                self.assertAlmostEqual(gain, component[a+'Brightness'], places=6)
                self.assertAlmostEqual(other_gain, component[b+'Brightness'], places=6)
                self.assertEqual(angle, component['LightTerminatorAngle'])
        self.assertEqual(table, {})

    def test_shader_records(self):
        data = (GAME / 'Content/GlobalShaderCache-PC-D3D-SM3.bin').read_bytes()
        for name, offset, version, params in (
                (b'THeightFogVertexShader<1>', 1460991, 0xfffe0300, [b'ScreenToWorld', b'FogMaxHeight']),
                (b'FOneLayerFogPixelShader', 1457771, 0xffff0300, [b'FogInScattering', b'SharedFogParameter2']),
                (b'TExponentialHeightFogPixelShader', 1458881, 0xffff0300, [b'SharedFogParameter3'])):
            self.assertIn(name, data[offset-220:offset])
            shader, comment, tag = unpack_from('<II4s', data, offset-8)
            self.assertEqual((shader, comment & 0xffff, tag), (version, 0xfffe, b'CTAB'))
            for key in params:
                self.assertIn(key, data[offset:offset+4*(comment >> 16)])


if __name__ == '__main__':
    unittest.main()
