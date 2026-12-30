"""Cross-check the simulation timings and defuse bounds against the supplied packages."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import level
import loadout_audio
import models
import scripts


class BombKit(unittest.TestCase):
    def test_objective_data(self):
        game = level.Package(scripts.DEFAULT_PACKAGE)
        self.assertEqual(game.properties(36276)[0]['ExplodeTime'], 40)
        self.assertEqual(game.properties(3382)[0]['BombDefuseTime'], 5)
        base = game.properties(36203)[0]
        self.assertEqual(base['BombDefuseTime'], 7)
        self.assertEqual(struct.unpack('<ff', base['WeaponRange']), (0, 100))
        mesh = level.Package(next(models.SOURCE.rglob('C4.upk')))
        for kit, seconds in [('Base', 7), ('Techkit', 5)]:
            weapon = level.Package(next(models.SOURCE.rglob(f'SA2Weapon_C4{kit}.upk')))
            pin = loadout_audio.tagged(weapon, 18, 'TakePinOutAnimData')
            self.assertEqual(pin['Duration'], seconds)
            self.assertEqual(weapon.properties(18)[0].get('BombDefuseTime', base['BombDefuseTime']), seconds)
            volume = weapon.properties(20)[0]['C4MeshDefuseVolume']
            component = weapon.properties(volume)[0]
            name = weapon.path(component['StaticMesh'])
            index, = [i for i, e in mesh.exports.items() if e.kind == 'StaticMesh' and mesh.path(i) == name]
            bounds = struct.unpack_from('<6f', mesh.data, mesh.properties(index)[1])
            for sign, expected in [(-1, (-28.923, -23.061, -3.381)), (1, (26.24, 22.824, 6.522))]:
                for i, scale in enumerate(component['Scale3D']):
                    actual = (bounds[i] + sign * bounds[i+3]) * scale
                    self.assertAlmostEqual(actual, expected[i], delta=.002)


if __name__ == '__main__':
    unittest.main()
