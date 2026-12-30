"""Verify every serialized optical reflection against the supplied UE3 packages."""
from functools import lru_cache
from pathlib import Path
from struct import unpack
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import optic_probes
from level import DEFAULT_MAP, Package
from water import cube, probes


COUNTS = {
    'WareHouse': 50, 'CrossCounter': 32, 'Duo': 29, '3Supply': 59, 'ASupply': 34,
    'CastleTown': 44, 'MGarden': 32, 'Mansion': 88, 'NigerDelta': 53, 'RadarSite': 43,
    'Salvatore': 46, 'StormVill': 54, 'Waterfall': 40,
}


@unittest.skipUnless(DEFAULT_MAP.is_dir(), 'Requires the extracted SA2 client')
class OpticProbes(unittest.TestCase):
    def test_all_maps(self):
        package = lru_cache(maxsize=1)(Package)
        with TemporaryDirectory() as folder:
            assets = Path(folder)
            self.assertEqual(optic_probes.build(assets=assets), 604)
            self.assertEqual(len(list(assets.rglob('optic-probes.bin'))), 13)
            for name, count in COUNTS.items():
                with self.subTest(map=name):
                    prefix = Path() if name == 'WareHouse' else Path('maps') / name
                    path = assets / prefix / 'optic-probes.bin'
                    self.assertEqual(path.stat().st_size, 12 + count * (12 + 6 * 64 * 64 * 3))
                    captures = list(probes(DEFAULT_MAP.parent / name))
                    self.assertEqual(len(captures), count)
                    with path.open('rb') as stream:
                        self.assertEqual(unpack('<4sII', stream.read(12)), (b'OPC1', count, 64))
                        for center, (source, ref) in captures:
                            self.assertEqual(unpack('<3f', stream.read(12)), tuple(center))
                            for face in cube(package(source), ref):
                                rgb = stream.read(64 * 64 * 3)
                                self.assertTrue(rgb == face, f'{name} capture {ref} face mismatch')
                                self.assertGreater(np.ptp(np.frombuffer(rgb, 'u1')), 0)
                        self.assertEqual(stream.read(), b'')
                    installed = optic_probes.ASSETS / prefix / path.name
                    if installed.exists():
                        self.assertTrue(installed.read_bytes() == path.read_bytes(), f'Stale probes on {name}')

    def test_incomplete_cube_preserves_installed_data(self):
        with TemporaryDirectory() as folder, patch.object(optic_probes, 'cube', return_value=()):
            output = Path(folder) / 'optic-probes.bin'
            output.write_bytes(b'previous build')
            with self.assertRaisesRegex(ValueError, 'Invalid capture size'):
                optic_probes.export(DEFAULT_MAP, output)
            self.assertEqual(output.read_bytes(), b'previous build')
            self.assertFalse(output.with_suffix('.bin.tmp').exists())


if __name__ == '__main__':
    unittest.main()
