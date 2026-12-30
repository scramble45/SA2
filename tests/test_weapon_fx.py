"""Verify weapon effects against the supplied first-person archetypes and material graph."""
from pathlib import Path
from tempfile import TemporaryDirectory
import sys
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import loadout_audio, scripts, weapon_fx as wf

fx = wf.fx


@unittest.skipUnless((fx.SOURCE/'FX').is_dir(), 'Extract SA2 content first')
class WeaponFXTest(unittest.TestCase):
    def test_fire_camera(self):
        for name, index in [('M4A1', 127), ('M16', 21), ('AK47', 134), ('USP45', 25)]:
            pkg = fx.Package(fx.SOURCE/f'Archetypes/AT_Original/Weapons/SA2Weapon_{name}.upk')
            props = pkg.properties(index)[0]
            self.assertTrue(props['bUsedFireFOV'] and props['bUsedRadialBlur'])
            self.assertAlmostEqual(props['FireFOVMax'], 3)
            self.assertAlmostEqual(props['FireFOVIncrease'], .35)
            self.assertAlmostEqual(props['FireFOVBlendTime'], .18)
            self.assertAlmostEqual(props['Duration'], .08)
            component = pkg.properties(props['RadialBlur'])[0]
            self.assertAlmostEqual(component['BlurScale'], .7)
            self.assertAlmostEqual(component['BlurOpacity'], .6)
            self.assertEqual(component['BlurFalloffExponent'], 1)
            if name == 'M16':
                recovery = loadout_audio.tagged(pkg, index, 'PostFireAnimData')
                self.assertEqual(recovery['ArmAnimName'], 'FP_PostFire_M16')
                self.assertAlmostEqual(recovery['Duration'], 1.02)

    def test_distortion(self):
        env = fx.Package(fx.SOURCE/'FX/Env_FX/Env_FX_01.upk')
        wp = fx.Package(fx.SOURCE/'FX/Weapon_FX/Weapon_FX_01.upk')
        self.assertEqual(wp.path(-258), env.path(23))
        def props(i):
            return env.properties(i)[0]
        def link(i, key):
            return fx.structs(env, i, props(i)[key])
        self.assertEqual(link(23, 'Distortion')['Expression'], 1123)
        for i, a, b in [(1123, 1122, 2261), (1122, 1121, 1120), (1121, 439, 2590), (1120, 2262, 438)]:
            self.assertEqual((link(i, 'A')['Expression'], link(i, 'B')['Expression']), (a, b))
        self.assertTrue(link(1121, 'B')['MaskA'])
        self.assertEqual(props(438)['R'] * props(439)['R'], 15)
        self.assertEqual((props(2261)['Texture'], props(2262)['Texture']), (2786, 2860))
        self.assertEqual(props(2786)['UnpackMin'], -1)
        self.assertFalse(props(2786)['SRGB'])
        self.assertEqual([s for s in wf.SYSTEMS + wf.SNIPER + wf.SMG
                          if any(l[1] == 2786 for l in wf.bursts(wp, s))], [21551, 21558, 21565, 21563])

    def test_pistol_flash_assignments(self):
        wp = fx.Package(fx.SOURCE/'FX/Weapon_FX/Weapon_FX_01.upk')
        for name, gun, attachment, first, third in [
                ('USP45', 25, 27, 21557, 21558), ('B93R', 26, 28, 21557, 21560),
                ('DesertEagle', 63, 67, 21560, 21560), ('Magnum', 16, 17, 21560, 21560),
                ('Anaconda', 25, 27, 21560, 21560)]:
            pkg = fx.Package(fx.SOURCE/f'Archetypes/AT_Original/Weapons/SA2Weapon_{name}.upk')
            for export, expected in [(gun, first), (attachment, third)]:
                link = pkg.properties(export)[0]['MuzzleFlashPSCTemplate']
                self.assertEqual(pkg.path(link), wp.path(expected))

    def test_sources(self):
        wp = fx.Package(fx.SOURCE/'FX/Weapon_FX/Weapon_FX_01.upk')
        env = fx.Package(fx.SOURCE/'FX/Env_FX/Env_FX_01.upk')
        for name, index, system in [('M4A1', 127, 21550), ('AK47', 134, 21550), ('AK47', 136, 21551), ('USP45', 25, 21557),
                                    ('TRG21', 117, 21564), ('TRG21', 120, 21565)]:
            pkg = fx.Package(fx.SOURCE/f'Archetypes/AT_Original/Weapons/SA2Weapon_{name}.upk')
            props = pkg.properties(index)[0]
            self.assertEqual(pkg.path(props['MuzzleFlashPSCTemplate']), wp.path(system))
            if name == 'TRG21':
                self.assertEqual(pkg.path(props['ShellEjectPSCTemplate']), wp.path(system + 8))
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
        self.assertEqual([len(list(wf.bursts(wp, s))) for s in wf.SYSTEMS], [5, 5, 2, 4, 1, 1, 1, 1])

    @unittest.skipUnless(scripts.DEFAULT_PACKAGE.with_name('UDKBase.u').is_file(), 'Extract UDKBase')
    def test_explosion_channels(self):
        pkg = scripts.Package(scripts.DEFAULT_PACKAGE.with_name('UDKBase.u'))
        light = pkg.exports[325]
        self.assertEqual(light.name, 'Default__UDKExplosionLight')
        defaults = pkg.tags(light.offset + 4, light.offset + light.size)[0]
        self.assertFalse(defaults['CastShadows'])
        channels = fx.structs(pkg, 325, defaults['LightingChannels'])
        self.assertTrue(channels['Weapon1'] and channels['Character3'])

    def test_chip_material(self):
        env = fx.Package(fx.SOURCE/'FX/Env_FX/Env_FX_01.upk')
        self.assertEqual(env.properties(1882)[0]['Texture'], 2909)
        self.assertAlmostEqual(env.properties(669)[0]['R'], .8)
        for k in ('A', 'B'):
            self.assertTrue(fx.structs(env, 1627, env.properties(1627)[0][k])['MaskA'])

    def test_water_materials(self):
        env = fx.Package(fx.SOURCE/'FX/Env_FX/Env_FX_01.upk')
        for i, sheet in [(2459, 2919), (2460, 2918), (2462, 2922)]:
            self.assertEqual(env.properties(i)[0]['Texture'], sheet)
        for i, k, mask in [(1662, 'A', 'MaskA'), (1666, 'A', 'MaskR'), (1666, 'B', 'MaskA')]:
            self.assertTrue(fx.structs(env, i, env.properties(i)[0][k])[mask])

    def test_grenade_materials(self):
        pkg = fx.Package(fx.SOURCE/'Archetypes/AT_Original/ImpactInfos/ImpactInfos.upk')
        wp = fx.Package(fx.SOURCE/'FX/Weapon_FX/Weapon_FX_01.upk')
        weapon = fx.Package(fx.SOURCE/'Archetypes/AT_Original/Weapons/SA2Weapon_G400.upk')
        light = weapon.exports[weapon.properties(41)[0]['ExplosionLightArchetype']]
        shift = weapon.tags(light.offset + 8, light.offset + light.size)[0]['TimeShift']
        keys = fx.structs(weapon, 35, shift, True)
        np.testing.assert_allclose([k['StartTime'] for k in keys], [0, .2])
        self.assertEqual([k['Radius'] for k in keys], [800, 600])
        self.assertEqual([k['Brightness'] for k in keys], [8, 4])
        self.assertEqual([k['LightColor'][0] for k in keys], [255, 226])
        self.assertEqual(pkg.path(-36), wp.path(14265))
        self.assertEqual(wp.properties(14265)[0]['Parent'], 124)
        self.assertEqual(wp.properties(124)[0]['BlendMode'], 'BLEND_Modulate')
        self.assertEqual(wp.properties(14165)[0]['Texture'], 22468)
        self.assertAlmostEqual(wp.properties(13929)[0]['R'], .06)
        fade, = wf.loadout_audio.tagged(wp, 14265, 'ScalarParameterValues', array=True)
        self.assertEqual(fade['CycleTime'], 7)
        np.testing.assert_allclose(fx.curve(wp, 14265, fade['ParameterValueCurve']), [[.3, 1], [1, 0]])
        rows = wf.loadout_audio.tagged(pkg, 6, 'ImpactEffects', array=True)
        for row in rows:
            self.assertEqual(row['GrenadeImpactSound'], row['GrenadeImpactWallSound'])
            self.assertFalse(row['GrenadeImpactTemplate'])
            surface = row['MaterialType']
            if surface in wf.BLAST_SYSTEMS:
                self.assertEqual(pkg.path(row['GrenadeProjExplosionTemplate']),
                                 wp.path(wf.BLAST_SYSTEMS[surface]))
        self.assertTrue(set(wf.BLAST_SYSTEMS) <= {r['MaterialType'] for r in rows})

    def test_bursts(self):
        with TemporaryDirectory() as d:
            out = Path(d)
            wf.build(out=out)
            self.assertEqual(len(list(out.glob('*.rgba'))), 42)
            self.assertTrue((out/'2901.rgba').is_file())
            with (out/'g400-lods.txt').open() as stream:
                self.assertEqual(stream.readline().split(), ['GL01', '6', '8'])
                for surface, mid, far in [('Stone', 2000, 4000), ('Metal', 1800, 3000),
                                          ('Wood', 1500, 3000), ('Clay', 1800, 3000),
                                          ('StagnantWater', 1500, 2500), ('Water', 1500, 3000)]:
                    name, a, b = stream.readline().split()
                    self.assertEqual((name, float(a), float(b)), (surface, mid, far))
                    for tier in (1, 2):
                        for _ in range(8):
                            fragments, chips, spray, ring, count = map(float, stream.readline().split())
                            if tier == 2:
                                self.assertEqual((fragments, chips), (0, 0))
                            if surface == 'Water':
                                self.assertAlmostEqual(ring, .2 if tier == 1 else .3)
                            if surface == 'StagnantWater':
                                self.assertEqual(spray, 7 if tier == 1 else 5)
                            rows = np.asarray([stream.readline().split() for _ in range(int(count))], float)
                            self.assertEqual(rows.shape, (int(count), 107))
                            self.assertTrue(np.isfinite(rows).all())
                            if surface == 'Metal':
                                sparks = sum(rows[:, 1] == 21189)
                                self.assertIn(sparks, (3, 4) if tier == 1 else (0,))
                            if surface == 'Water':
                                self.assertEqual(sum(rows[:, 1] == 21221), tier - 1)
                self.assertFalse(stream.read())
            with (out/'metal-trails.txt').open() as stream:
                self.assertEqual(stream.readline().split(), ['MT01', '8', '30.0'])
                curve = np.array([stream.readline().split() for _ in range(13)], float)
                self.assertEqual(curve.shape, (13, 5))
                self.assertTrue((np.diff(curve[:, 0]) > 0).all())
                self.assertEqual(curve[-1, 4], 0)
                counts = set()
                for _ in range(8):
                    count = int(stream.readline())
                    counts.add(count)
                    rows = np.array([stream.readline().split() for _ in range(count)], float)
                    self.assertEqual(rows.shape, (count, 9))
                    self.assertTrue((np.linalg.norm(rows[:, :3] - [50, 0, 0], axis=1) <= 30).all())
                    self.assertTrue(np.isin(rows[:, 3], [1, 2]).all())
                    self.assertTrue(((rows[:, 7] >= .5) & (rows[:, 7] <= .8)).all())
                self.assertEqual(counts, {4, 5, 6})
                self.assertFalse(stream.read())
            with (out/'chips.txt').open() as stream:
                self.assertEqual(stream.readline().strip(), 'CH01 8 102')
                vertices = np.asarray([stream.readline().split() for _ in range(102)], float)
                self.assertEqual(vertices.shape, (102, 5))
                self.assertTrue(((vertices[:, 3:] >= 0) & (vertices[:, 3:] <= 1)).all())
                for surface, lo, hi in [('Stone', 1, 2), ('Metal', 5, 6), ('Wood', 2, 2),
                                        ('StagnantWater', 1, 2)]:
                    self.assertEqual(stream.readline().strip(), surface)
                    for _ in range(8):
                        count = int(stream.readline())
                        self.assertTrue(lo <= count <= hi)
                        rows = np.asarray([stream.readline().split() for _ in range(count)], float)
                        self.assertEqual(rows.shape, (count, 104))
                        self.assertTrue(np.isfinite(rows).all())
                        self.assertTrue(((rows[:, 9] >= -1000) & (rows[:, 9] <= -800)).all())
                        if surface == 'Metal':
                            self.assertTrue((rows[:-3, 4] <= 500).all())
                            self.assertTrue((rows[-3:, 4] >= 600).all())
                        if surface == 'Wood':
                            self.assertTrue((rows[:, 10:13] <= 1).all())
                self.assertFalse(stream.read())
            with (out/'water-mesh.txt').open() as stream:
                self.assertEqual(stream.readline().strip(), 'WM01 8')
                for mesh, count in [(22398, 432), (22399, 12)]:
                    self.assertEqual(stream.readline().split(), [str(mesh), str(count)])
                    vertices = np.asarray([stream.readline().split() for _ in range(count)], float)
                    self.assertEqual(vertices.shape, (count, 5))
                    self.assertTrue(np.isfinite(vertices).all())
                for surface in ('Water', 'StagnantWater'):
                    stagnant = surface == 'StagnantWater'
                    for layer, life in enumerate((1.2, 1.3, .4 if stagnant else .2)):
                        name, mesh, delay = stream.readline().split()
                        self.assertEqual((name, int(mesh)), (surface, 22398 if layer == 2 else 22399))
                        self.assertAlmostEqual(float(delay), .1 if stagnant and layer == 2 else 0)
                        rows = np.asarray([stream.readline().split() for _ in range(8)], float)
                        self.assertEqual(rows.shape, (8, 104))
                        self.assertTrue(np.isfinite(rows).all())
                        np.testing.assert_allclose(rows[:, 0], life)
                        if layer == 0:
                            np.testing.assert_allclose(rows[:, 9], -500 if stagnant else -400)
                        else:
                            np.testing.assert_allclose(rows[:, 4:10], 0)
                        keys = rows[:, 13:].reshape(8, 13, 7)
                        self.assertTrue((np.max(keys[:, :, :3], axis=1) > 0).all())
                        self.assertTrue((np.max(keys[:, :, 6], axis=1) > 0).all())
                self.assertFalse(stream.read())
            with (out/'fractures.txt').open() as stream:
                self.assertEqual(stream.readline().strip(), 'FR01 8')
                for mesh, count in [(22397, 114), (22400, 72)]:
                    self.assertEqual(stream.readline().split(), [str(mesh), str(count)])
                    data = np.array([stream.readline().split() for _ in range(count)], float)
                    self.assertEqual(data.shape, (count, 8))
                    self.assertTrue(np.isfinite(data).all())
                for surface in ('Stone', 'Wood', 'Clay', 'StagnantWater'):
                    mesh = 22400 if surface == 'Wood' else 22397
                    self.assertEqual(stream.readline().split(), [surface, str(mesh)])
                    for _ in range(8):
                        count = int(stream.readline())
                        self.assertTrue(5 <= count <= 7)
                        data = np.array([stream.readline().split() for _ in range(count)], float)
                        self.assertEqual(data.shape, (count, 62))
                        self.assertTrue(np.isfinite(data).all())
                        self.assertTrue((data[:, 10] < 0).all())
                        self.assertTrue(((data[:, 1] == 0) == (surface == 'Clay')).all())
                self.assertFalse(stream.read())
            mark = np.fromfile(out/'g400-scorch.rgba', 'u1', offset=8).reshape(512, 512, 4)
            self.assertFalse(mark[0, 0, :3].any())
            np.testing.assert_array_equal(mark[256, 256, :3], [188, 187, 188])
            for surface, count in [('Metal', 26), ('Wood', 36), ('Clay', 30),
                                   ('Water', 42), ('StagnantWater', 34)]:
                with (out/f'g400-{surface}.txt').open() as stream:
                    self.assertEqual(stream.readline().split(), ['G400', '8'])
                    for _ in range(8):
                        self.assertEqual(int(stream.readline()), count)
                        data = np.asarray([stream.readline().split() for _ in range(count)], float)
                        self.assertEqual(data.shape, (count, 107))
                        self.assertTrue(np.isfinite(data).all())
                        self.assertLess(max(data[:, 0] + data[:, 4]), 8)
                        for row in data:
                            grid = int(row[3])
                            rows = 1 if row[2] == 2915 else min(4, grid)
                            frames = row[16:].reshape(13, 7)[:, 6]
                            self.assertTrue(((frames >= 0) & (frames < grid*rows)).all())
                    self.assertFalse(stream.read())
            with (out/'g400.txt').open() as stream:
                self.assertEqual(stream.readline().split(), ['G400', '8'])
                for _ in range(8):
                    count = int(stream.readline())
                    self.assertEqual(count, 20)
                    data = np.asarray([stream.readline().split() for _ in range(count)], float)
                    self.assertEqual(data.shape, (20, 107))
                    self.assertTrue(np.isfinite(data).all())
                    self.assertEqual(set(data[:, 2]), {2789, 2792, 2823, 2829, 2861, 2878, 2888, 2908})
                    fire, = data[data[:, 2] == 2888]
                    self.assertEqual(fire[3], 8)
                    self.assertAlmostEqual(fire[4], .3)
                    for row in data[data[:, 3] == 8]:
                        indices = row[16:].reshape(13, 7)[:, 6]
                        self.assertTrue(np.all(np.diff(indices) > 0))
                        self.assertTrue(np.all((indices >= 0) & (indices <= 31)))
                    self.assertAlmostEqual(max(data[:, 0]), 2.7)
                self.assertFalse(stream.read())
            with (out/'bursts.txt').open() as stream:
                self.assertEqual(stream.readline().split(), ['WF01', '8'])
                for point in wf.sockets(fx.SOURCE):
                    self.assertEqual(tuple(map(float, stream.readline().split())), point)
                for idx in wf.SYSTEMS:
                    for variant in range(8):
                        code, n, size = map(int, stream.readline().split())
                        self.assertEqual((code, n), (idx, variant))
                        self.assertTrue(1 <= size <= 12)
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
                self.assertEqual(stream.readline().strip(), 'TRG21')
                for point in wf.trg_sockets(fx.SOURCE):
                    self.assertEqual(tuple(map(float, stream.readline().split())), point)
                for system in wf.SNIPER + wf.SMG + (wf.BIG_PISTOL,):
                    if system == wf.BIG_PISTOL:
                        self.assertEqual(stream.readline().strip(), 'PistolBig')
                    if system == wf.SMG[0]:
                        self.assertEqual(stream.readline().strip(), 'MP5')
                        for point in wf.mp5_sockets(fx.SOURCE):
                            self.assertEqual(tuple(map(float, stream.readline().split())), point)
                    for variant in range(8):
                        code, n, size = map(int, stream.readline().split())
                        self.assertEqual((code, n), (system, variant))
                        self.assertTrue(1 <= size <= 12)
                        data = np.asarray([stream.readline().split() for _ in range(size)], float)
                        self.assertEqual(data.shape, (size, 106))
                        self.assertTrue(np.isfinite(data).all())
                        if system == wf.BIG_PISTOL:
                            np.testing.assert_array_equal(data[:, 1], [2860, 2823])
                            np.testing.assert_allclose(data[:, 3], [.5, .08])
                        if system == 21565:
                            self.assertEqual(sum(data[:, 0] == 21445), 3)
                        if system >= 21572:
                            self.assertEqual(size, 1)
                            self.assertEqual(data[0, 3], 1)
                self.assertEqual(stream.readline().strip(), 'Primaries')
                for system in wf.EXTENDED:
                    for variant in range(8):
                        code, n, size = map(int, stream.readline().split())
                        self.assertEqual((code, n), (system, variant))
                        self.assertTrue(1 <= size <= 16)
                        data = np.asarray([stream.readline().split() for _ in range(size)], float)
                        self.assertEqual(data.shape, (size, 106))
                        self.assertTrue(np.isfinite(data).all())
                        self.assertTrue(np.all((data[:, 3] > 0) & (data[:, 3] <= 2)))
                        if system in (21570, 21571):
                            self.assertEqual(size, 1)
                            self.assertEqual(data[0, 1], 22549)
                            self.assertEqual(data[0, 3], 2 if system == 21570 else 1)
                        if system in (21506, 21507):
                            self.assertEqual(sum(data[:, 1] == 2907), 3)
                self.assertFalse(stream.read())


if __name__ == '__main__':
    unittest.main()
