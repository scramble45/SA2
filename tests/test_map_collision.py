"""Check the exported map starts, camera directions and collision sampling."""
import json
import math
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import level
import map_collision as mc


class CollisionTests(unittest.TestCase):
    @unittest.skipUnless(level.DEFAULT_MAP.is_dir(), 'Requires extracted SA2 maps')
    def test_ladder_defaults_and_cues(self):
        import scripts
        game = level.Package(scripts.DEFAULT_PACKAGE)
        self.assertEqual(game.properties(4716)[0]['LadderSpeed'], 300)
        engine = level.Package(scripts.DEFAULT_PACKAGE.with_name('Engine.u'))
        defaults = engine.properties(15179)[0]
        count = 0
        for path in level.DEFAULT_MAP.parent.glob('*/*_LD.umap'):
            pkg = level.Package(path)
            for i, obj in pkg.exports.items():
                if obj.kind != 'LadderVolume':
                    continue
                count += 1
                props = {**defaults, **pkg.properties(i)[0]}
                self.assertFalse(props.get('bAllowLadderStrafing', False))
                self.assertEqual(props['ClimbDir'], (0, 0, 1))
                cue = {'MGarden': 'Ladderstep_wood_Common', 'NigerDelta': 'metal_male'}.get(
                    path.parent.name, 'Ladderstep_metal_Common')
                for field in ('ClimbUpSound', 'ClimbDownSound'):
                    self.assertEqual(pkg.imports[props[field]].name, f'SA2_Char_Footstep_{cue}_01_Cue')
        self.assertEqual(count, 9)

    def test_ground_intervals_preserve_gaps(self):
        cells = {(x, y): z for x, z in ((-1, 0), (0, 0), (2, 0), (3, 12)) for y in (-1, 0)}
        cells[-1, 2] = 0
        self.assertEqual(sorted(mc.surface_boxes(cells, 10)), [
            (-10, -10, -16, 10, 10, 0),
            (-10, 20, -16, 0, 30, 0),
            (20, -10, -16, 30, 10, 0),
            (30, -10, -4, 40, 10, 12),
        ])

    def test_vertical_clearance(self):
        grid = mc.Grid([(-80, -80, z-16, 80, 80, z) for z in (-160, 0, 120)])
        self.assertEqual(list(grid.floors(0, 0)), [120, -160])
        self.assertFalse(list(grid.floors(105, 0)))

    def test_skewed_ramp_follows_the_tread(self):
        # Both pairs of axis extremes differ by 120 in Z. The wide edges,
        # not the two isolated corners, tell us the ramp rises along Y.
        points = [(x+y/4, y, y/2-z) for x in (0, 200) for y in (0, 240) for z in (0, 16)]
        for swap in (False, True):
            boxes = list(mc.slabs([(y, x, z) if swap else (x, y, z) for x, y, z in points]))
            self.assertGreater(len(boxes), 1)
            axis = 0 if swap else 1
            for box in boxes:
                self.assertAlmostEqual(box[5], (box[axis]+box[axis+3])/4)
            self.assertLessEqual(max(b[5]-a[5] for a, b in zip(boxes, boxes[1:])), 14.001)

    def test_sloped_headroom_below_flat_roof(self):
        floor = [(x, y, z) for x in (0, 320) for y in (0, 144) for z in (-32, x/2)]
        roof = [(x, y, z) for x in (0, 320) for y in (0, 144) for z in (208+x/2, 500)]
        grid = mc.Grid([*mc.slabs(floor), *mc.slabs(roof)])
        for x in range(0, 321, 8):
            top, feet = grid.floors(x, 72)
            self.assertEqual(top, 500)
            self.assertAlmostEqual(feet, x/2, delta=20)

    def test_short_bevel_does_not_lift_flat_base(self):
        profile = [(0, 0), (300, 0), (320, 120), (0, 120)]
        wedge = [(x, y, z) for x, z in profile for y in (0, 100)]
        self.assertEqual(list(mc.slabs(wedge)), [[0, 0, 0, 320, 100, 120]])

    @unittest.skipUnless(all((mc.DESTINATION/name/'warehouse.txt').exists()
                             for name in ('3Supply', 'StormVill')), 'Requires converted map collision')
    def test_running_jump_locations(self):
        def grid(name):
            rows = (mc.DESTINATION/name/'warehouse.txt').read_text().splitlines()
            return mc.Grid(tuple(map(float, row.split()[1:])) for row in rows if row.startswith('box '))

        # The 3Supply B entrance remains open while the west wall blocks
        # the old unsupported route around the back of the warehouse.
        supply = grid('3Supply')
        self.assertNotIn(90, supply.floors(-1728, 3424))
        self.assertIn(90, supply.floors(-1570, 1500))
        self.assertIn(90, supply.floors(-1290, 3000))
        storm = grid('StormVill')
        self.assertIn(680, storm.floors(-4000, -1440))
        self.assertIn(724, storm.floors(-3620, -480))

    @unittest.skipUnless((mc.DESTINATION/'3Supply/collision.json').exists(),
                         'Build with python3 tools/map_collision.py first')
    def test_all_two_team_starts(self):
        coverage = json.loads((ROOT/'docs/map-coverage.json').read_text())
        for name, record in coverage.items():
            with self.subTest(name=name):
                directory = mc.DESTINATION / name
                data = level.read_level(level.DEFAULT_MAP.parent / name)
                report = json.loads((directory/'collision.json').read_text())
                starts = [tuple(map(float, row.split()[1:]))
                          for row in (directory/'warehouse.txt').read_text().splitlines()
                          if row.startswith('spawn ')]
                self.assertEqual(len(starts), 2 * record['starts_per_team'])
                self.assertEqual(len(starts), len(data['spawns']))
                self.assertEqual(len(starts), report['connected'])
                for actor, (team, x, y, feet, yaw) in zip(data['spawns'], starts):
                    ax, ay, az = actor['location']
                    self.assertEqual(team, actor['team'])
                    self.assertAlmostEqual(x, ax, delta=.00051)
                    self.assertAlmostEqual(y, ay, delta=.00051)
                    self.assertAlmostEqual(feet, az-66, delta=16)
                    self.assertAlmostEqual(yaw, actor['rotation'][1]*math.tau/65536, delta=.00000051)

    @unittest.skipUnless((mc.DESTINATION/'Lobby/camera.txt').exists(),
                         'Build with python3 tools/preview_cameras.py first')
    def test_camera_exports(self):
        for name, package, export, z in (
            ('First_5min', 'Final_F5min_P.umap', 25, 2266.0),
            ('WaveDefence', 'Final_WaveDefence_P.umap', 220, 108.0),
            ('Lobby', 'Final_Lobby_P.umap', 25, 1253.049560546875),
        ):
            with self.subTest(name=name):
                props, _ = level.Package(level.DEFAULT_MAP.parent / name / package).properties(export)
                pitch, yaw, _ = props['Rotation']
                expected = (*props['Location'][:2], z, yaw*math.tau/65536, pitch*math.tau/65536)
                rows = (mc.DESTINATION/name/'camera.txt').read_text().splitlines()
                self.assertEqual(len(rows), 1)
                values = list(map(float, rows[0].split()))
                self.assertEqual(len(values), 5)
                for actual, reference in zip(values, expected):
                    self.assertAlmostEqual(actual, reference, delta=1e-6)


if __name__ == '__main__':
    unittest.main()
