"""Check the directional animation banks against the original baked forward poses."""

from struct import unpack
import unittest

import numpy as np

if __package__:
    from .test_models import OUT, batches, stream
    from .test_preview_poses import BODY, FAMILIES, skin
else:
    from test_models import OUT, batches, stream
    from test_preview_poses import BODY, FAMILIES, skin


ROOT = OUT / 'movement'
GROUPS = ('AR', 'PT', 'KN', 'GN', 'SMG', 'SR')
GAITS = ('Walk', 'Run', 'Sit')
DIRECTIONS = ('F', 'RF', 'R', 'RB', 'B', 'LB', 'L', 'LF')
JUMPS = ('M_Jump', 'M_F_jump', 'M_R_jump', 'M_B_jump', 'M_L_jump')
STAGES = ('Start', 'Fall', 'PreLand', 'Land')
JOINT = np.dtype([('parent', '<u4'), ('upper', '<u4'), ('pivot', '<f4', 3)])


def read_bank(name):
    with (ROOT / (name + '.pose')).open('rb') as f:
        magic, count, bones, clips = unpack('<4sIII', f.read(16))
        if magic != b'PSE1' or clips != 176 or not 0 < count < 300000 or bones not in (82, 118):
            raise ValueError(f'Invalid movement bank for {name}')
        body = np.fromfile(f, BODY, count)
        motions = {}
        for _ in range(clips):
            raw, samples, duration = unpack('<16sIf', f.read(24))
            key = raw.rstrip(b'\0').decode('ascii')
            if key in motions or not 2 <= samples <= 60:
                raise ValueError(f'Invalid motion {key}')
            rows = np.fromfile(f, '<f4', samples*bones*12).reshape(samples, bones, 3, 4)
            motions[key] = duration, rows
        if f.read():
            raise ValueError(f'Unexpected trailing data in {name}')
    return body, motions


@unittest.skipUnless((ROOT / 'soldier.motion').is_file(), 'Run tools/locomotion.py first')
class Locomotion(unittest.TestCase):
    def test_bob_settings(self):
        import sys
        sys.path.insert(0, str(OUT.parents[1] / 'tools'))
        import models
        import scripts
        if not scripts.DEFAULT_PACKAGE.exists():
            self.skipTest('Requires original SA2 packages')
        family = models.Package(scripts.DEFAULT_PACKAGE).properties(13791)[0]
        self.assertEqual((family['WalkBobSpeed'], family['RunBobSpeed']), (1, 1.5))
        for name, index in {'M4A1': 127, 'M16': 21, 'AK47': 134, 'MP5': 119, 'TRG21': 117,
                            'Magnum': 16, 'USP45': 25, 'Gurkha': 23, 'G400': 37}.items():
            pkg = models.Package(next(models.SOURCE.rglob(f'SA2Weapon_{name}.upk')))
            props = pkg.properties(index)[0]
            self.assertAlmostEqual(props['BobAmplitudeX'], .078)
            self.assertAlmostEqual(props['BobAmplitudeY'], .03)

    def test_clips(self):
        expected = {f'M_{w}_{m}_{d}' for w in GROUPS for m in GAITS for d in DIRECTIONS}
        expected.update(f'W_{s}_{w}' for w in GROUPS for s in ('Ready', 'Sit_Ready'))
        expected.update(f'{stem}_{stage}' for stem in JUMPS for stage in STAGES)
        for prefix in FAMILIES:
            name = prefix + 'soldier'
            with self.subTest(model=name):
                body, animations = read_bank(name)
                self.assertEqual(animations.keys(), expected)
                self.assertTrue(np.isfinite(body['xyz']).all())
                self.assertGreaterEqual(body['weights'].min(), 0.)
                np.testing.assert_allclose(body['weights'].sum(axis=1), 1, atol=1.e-6)
                for key, (duration, rows) in animations.items():
                    self.assertTrue(np.isfinite(rows).all(), key)
                    self.assertEqual(rows.shape[1], 118 if '/f_' in prefix else 82)
                    self.assertLess(body['joints'].max(), rows.shape[1]-1)
                    self.assertGreater(duration, 0)
                    # Male AR, SMG and SR backward walks use 23 samples over 23/30 s.
                    extra = key in ('M_AR_Walk_B', 'M_SMG_Walk_B', 'M_SR_Walk_B') and '/f_' not in prefix
                    self.assertAlmostEqual(duration, (len(rows)-1+extra)/30, delta=.00001)
                    np.testing.assert_allclose(np.linalg.det(rows[:, -1, :, :3]), 1, atol=1.e-5)
                    if key.startswith('W_'):
                        self.assertEqual(len(rows), 2)
                    elif '_Sit_' in key:
                        self.assertEqual(len(rows), 30)
                for w in GROUPS:
                    for gait in GAITS:
                        starts = {animations[f'M_{w}_{gait}_{d}'][1][0].tobytes()
                                  for d in DIRECTIONS}
                        self.assertEqual(len(starts), 8)

    def test_secondary_motion(self):
        for prefix in FAMILIES:
            if '/f_' not in prefix:
                continue
            with self.subTest(model=prefix):
                body, clips = read_bank(prefix + 'soldier')
                weighted = set(body['joints'][body['weights'] > 0])
                self.assertTrue({94, 95}.issubset(weighted))
                moving = set()
                for name, (_, rows) in clips.items():
                    # Remove Spine003 rotation so a rigid torso turn cannot pass.
                    parent = rows[:, 6, :, :3].transpose(0, 2, 1)
                    local = parent[:, None] @ rows[:, 94:96, :, :3]
                    if (np.max(abs(local - local[:1]), axis=(0, 2, 3)) > .0001).all():
                        moving.add(name)
                self.assertEqual(len(moving), 141)
                self.assertTrue({'M_AR_Walk_RF', 'M_AR_Run_L', 'M_SR_Run_F',
                                 'M_F_jump_Start', 'M_F_jump_Land'}.issubset(moving))

    def test_tree(self):
        for prefix in FAMILIES:
            name = prefix + 'soldier'
            labels = (ROOT / (name + '.bones')).read_text().splitlines()
            with self.subTest(model=name), (ROOT / (name + '.motion')).open('rb') as f:
                magic, count, spine, helper = unpack('<4sIII', f.read(16))
                self.assertEqual(magic, b'MOT3')
                self.assertEqual(count+1, len(labels))
                self.assertEqual(labels[spine], 'Spine-Point001' if '/f_' in prefix else 'Point001')
                self.assertEqual(labels[helper], 'W_Helper')
                self.assertEqual(labels[-1], 'WeaponPoint')
                speeds = np.fromfile(f, '<f4', 144).reshape(6, 3, 8)
                np.testing.assert_allclose(speeds[0, 1], [303.6, 300.55, 248.95, 214.67,
                                                        197.34, 214.67, 248.95, 300.55], atol=.001)
                np.testing.assert_allclose(speeds[1, :, 0], [192.42, 337.97, 150.], atol=.001)
                np.testing.assert_array_equal(speeds[1], speeds[2])
                for group in (4, 5):
                    np.testing.assert_array_equal(speeds[0], speeds[group])
                joints = np.fromfile(f, JOINT, count)
                self.assertTrue((joints['parent'][1:] < np.arange(1, count)).all())
                self.assertTrue(np.isfinite(joints['pivot']).all())
                female = '/f_' in prefix
                neck = spine + (4 if female else 55)
                self.assertEqual(labels[neck], 'Bip001-Neck001' if female else 'Bip001-Neck1')
                self.assertEqual(labels[neck+1], 'Bip001-Head001' if female else 'Bip001-Head1')
                self.assertEqual(joints['parent'][neck], spine+3)
                self.assertEqual(joints['parent'][neck+1], neck)
                if female:
                    self.assertEqual((labels[9], labels[42]), ('Ani_Hair_Root', 'BoneHair_F_R03'))
                    self.assertEqual(labels[94:96], ['Bone001-Breast-L001', 'Bone001-Breast-R001'])
                    np.testing.assert_array_equal(joints['parent'][[9, 94, 95]], [8, 6, 6])
                self.assertEqual(joints['upper'][helper], 1)
                self.assertEqual(joints['upper'][labels.index('Bip001-L-Foot001')], 0)
                aim = np.fromfile(f, '<f4', 12*count*7).reshape(6, 2, count, 7)
                self.assertTrue(np.isfinite(aim).all())
                np.testing.assert_allclose(np.linalg.norm(aim[..., :4], axis=-1), 1, atol=.001)
                self.assertGreater(np.max(np.abs(aim[:, 0] - aim[:, 1])), .1)
                self.assertEqual(f.read(), b'')

    def test_radio(self):
        for prefix in FAMILIES:
            female = '/f_' in prefix
            with self.subTest(model=prefix), (ROOT / (prefix + 'soldier.radio')).open('rb') as f:
                magic, bones, total = unpack('<4sII', f.read(12))
                self.assertEqual((magic, bones, total), (b'ACT1', 117 if female else 81, 60))
                for index in range(total):
                    key, frames, seconds, blend = unpack('<IIff', f.read(16))
                    self.assertEqual((key, frames), (index, 42 if female and index == 23 else 41))
                    self.assertAlmostEqual(seconds, (frames-1)/30, delta=1.e-6)
                    self.assertAlmostEqual(blend, .15)
                    data = np.fromfile(f, '<f4', frames*bones*7).reshape(frames, bones, 7)
                    self.assertTrue(np.isfinite(data).all())
                    np.testing.assert_allclose(np.linalg.norm(data[..., :4], axis=-1), 1, atol=.001)
                    self.assertGreater(np.ptp(data[..., :3], axis=0).max(), .1)
                self.assertEqual(f.read(), b'')

    def test_smg_actions(self):
        counts = [31, 39, 96, 96, 61, 81, 5, 5]
        for prefix in FAMILIES:
            with self.subTest(model=prefix), (ROOT / (prefix + 'soldier.smg')).open('rb') as f:
                magic, bones, total = unpack('<4sII', f.read(12))
                self.assertEqual((magic, bones, total), (b'ACT1', 117 if '/f_' in prefix else 81, 8))
                for index, expected in enumerate(counts):
                    key, frames, seconds, blend = unpack('<IIff', f.read(16))
                    self.assertEqual((key, frames), (index, expected))
                    self.assertAlmostEqual(seconds, (frames-1)/30, delta=1.e-6)
                    self.assertAlmostEqual(blend, .15)
                    data = np.fromfile(f, '<f4', frames*bones*7).reshape(frames, bones, 7)
                    self.assertTrue(np.isfinite(data).all())
                    np.testing.assert_allclose(np.linalg.norm(data[..., :4], axis=-1), 1, atol=.003)
                self.assertEqual(f.read(), b'')

    def test_sniper_actions(self):
        counts = [34, 34, 96, 96, 61, 81, 61, 81, 46, 46, 46, 46]
        for prefix in FAMILIES:
            with self.subTest(model=prefix), (ROOT / (prefix + 'soldier.sniper')).open('rb') as f:
                magic, bones, total = unpack('<4sII', f.read(12))
                self.assertEqual((magic, bones, total), (b'ACT1', 117 if '/f_' in prefix else 81, 12))
                clips = []
                for index, expected in enumerate(counts):
                    key, frames, seconds, blend = unpack('<IIff', f.read(16))
                    self.assertEqual((key, frames), (index, expected))
                    self.assertAlmostEqual(seconds, (35 if index < 2 else frames-1) / 30, delta=1.e-6)
                    self.assertAlmostEqual(blend, .15)
                    data = np.fromfile(f, '<f4', frames*bones*7).reshape(frames, bones, 7)
                    self.assertTrue(np.isfinite(data).all())
                    np.testing.assert_allclose(np.linalg.norm(data[..., :4], axis=-1), 1, atol=.003)
                    if index in (6, 7, 10, 11):
                        self.assertFalse(np.allclose(data, clips[index-2]))
                    clips.append(data)
                self.assertEqual(f.read(), b'')

    def test_equipment(self):
        for prefix in FAMILIES:
            name = prefix + 'soldier'
            female = '/f_' in prefix
            with self.subTest(model=name), (ROOT / (name + '.actions')).open('rb') as f:
                magic, count, total = unpack('<4sII', f.read(12))
                self.assertEqual((magic, count, total), (b'ACT1', 117 if female else 81, 14))
                counts = [31, 39 if female else 31, 31, 31, 26, 26, 101, 101, 66, 66]
                counts.extend([92 if female else 91] * 2 + [66, 66])
                for index, expected in enumerate(counts):
                    key, frames, seconds, blend = unpack('<IIff', f.read(16))
                    self.assertEqual((key, frames), (index, expected))
                    self.assertAlmostEqual(seconds, (frames-1) / 30, delta=1.e-6)
                    self.assertAlmostEqual(blend, .15)
                    data = np.fromfile(f, '<f4', frames*count*7).reshape(frames, count, 7)
                    self.assertTrue(np.isfinite(data).all())
                    np.testing.assert_allclose(np.linalg.norm(data[..., :4], axis=-1), 1, atol=1.e-5)
                    self.assertGreater(np.ptp(data[..., :3], axis=0).max(), .1)
                self.assertEqual(f.read(), b'')

    def test_source_alignment(self):
        gear = [np.concatenate(list(batches(w)))[:, :3]
                for w in ('rifle', 'USP45/weapon', 'Gurkha/weapon')]
        for prefix in FAMILIES:
            name = prefix + 'soldier'
            body, motions = read_bank(name)
            model = np.concatenate(list(batches(name)))[:, :3]
            count = len(body) + len(gear[0])
            self.assertEqual(len(model), count)
            walk = stream(name, 20, count)
            crouch = stream(name+'-crouch', 31, count)
            # Compare the exact weapon-local coordinates and the body binding
            # to independently baked meshes and animations for all three slots.
            for i, weapon in enumerate(GROUPS[:3]):
                with self.subTest(model=name, weapon=weapon):
                    poses = [model, walk[7], crouch[0], crouch[22]]
                    if i:
                        path = ('USP45/' if i == 1 else 'Gurkha/') + name
                        source = stream(path, 52, len(body) + len(gear[i]))
                        poses = [source[j] for j in (0, 8, 21, 43)]
                    keys = [(f'W_Ready_{weapon}', 0), (f'M_{weapon}_Walk_F', 7),
                            (f'W_Sit_Ready_{weapon}', 0), (f'M_{weapon}_Sit_F', 21)]
                    for (key, index), source in zip(keys, poses, strict=True):
                        matrices = motions[key][1][index]
                        socket = matrices[-1]
                        placed = gear[i] @ socket[:, :3].T + socket[:, 3]
                        np.testing.assert_allclose(placed, source[len(body):], atol=.0001)
                        np.testing.assert_allclose(skin(body, matrices), source[:len(body)], atol=.0001)


if __name__ == '__main__':
    unittest.main()
