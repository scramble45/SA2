"""Compare the compact pistol rigs with direct source skinning."""
from pathlib import Path
import sys
import unittest
import wave

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import ak47
import hand_signals
import models
import pistols
import secondary
import sidearms

ROOT = models.ROOT / 'build/assets/pistols'


@unittest.skipUnless(ROOT.is_dir(), 'Run python3 tools/pistols.py first')
class PistolRig(unittest.TestCase):
    def test_remote_grips(self):
        # Compare the runtime socket transform against the original hand bone
        # applied directly to points on the barrel and the grip.
        points = np.array([[0, 0, 0], [25, 0, 6.5], [2, 1, 5]])
        with ak47.source() as archive:
            for gender in ('Male', 'Female'):
                pkg = secondary.third_person(models.SOURCE, gender)
                clips = {pkg.properties(i)[0]['SequenceName']: i for i, e in pkg.exports.items()
                         if e.kind == 'AnimSequence'}
                for family in sidearms.FAMILIES:
                    if not family.startswith(gender[0].lower()):
                        continue
                    rig = sidearms.body_model(archive, models.SOURCE, family, gender, pkg)
                    bones, helper, socket = rig[:3]
                    file = sidearms.family_path(family, 'soldier').with_suffix('.socket')
                    bank = np.fromfile(ROOT.parent / 'firing/USP45' / file, '<f4').reshape(2, 11, 3, 4)
                    for track, name in zip(bank, ('W_Fire_PT', 'W_Sit_Fire_PT')):
                        _, r, t = models.raw_tracks(pkg, clips[name], name, bones)
                        local = points @ socket[:, :3].T + socket[:, 3]
                        expected = local @ r[:, helper].transpose(0, 2, 1) + t[:, helper, None, :]
                        origin = expected[0, 0]
                        actual = (expected[0] - origin) @ track[:, :, :3].transpose(0, 2, 1)
                        actual += origin + track[:, None, :, 3]
                        np.testing.assert_allclose(actual, expected, atol=.0001)

    def test_effects_and_held_mesh(self):
        for weapon in pistols.WEAPONS:
            folder = ROOT / weapon
            for effect in ('shot', 'dry', 'near', 'far', 'equip', 'reload', 'empty-reload'):
                with self.subTest(weapon=weapon, effect=effect), wave.open(str(folder / (effect + '.wav'))) as f:
                    self.assertEqual((f.getframerate(), f.getnchannels(), f.getsampwidth()), (44100, 2, 2))
                    self.assertTrue(np.frombuffer(f.readframes(f.getnframes()), '<i2').any())
            with (folder / 'held.bin').open('rb') as f:
                n, w, h = np.fromfile(f, '<u4', 3)
                f.seek(int(3*w*h), 1)
                mesh = np.fromfile(f, '<f4').reshape(n, 8)
                self.assertLess(np.abs(mesh[:, :3]).max(), 25)

    def test_poses(self):
        with ak47.source() as archive:
            for weapon, source in pistols.WEAPONS.items():
                with self.subTest(weapon=weapon):
                    self.check_weapon(archive, weapon, source)

    def check_weapon(self, archive, weapon, source):
        folder = ROOT / weapon
        pkg = models.Package(next(models.SOURCE.rglob(f'Anim_PC_FP_{source}.upk')))
        mesh = f'- weapons and components/Pistol_{source}/Pistol_{source}_000_L0.psk'
        table = models.chunks(archive.read(mesh))
        bones = models.skeleton(table)
        bind = models.bind_pose(bones)
        root = sidearms.grip_joint(bones, source)
        points = models.records(table, 'PNTS0000', '(3,)<f4').astype(float)
        selection = {}
        list(models.mesh(archive, mesh, selection=selection))
        indices = sidearms.vertex_order(selection)
        ids = np.fromfile(folder / 'joints.bin', 'u1')
        with (folder / 'weapon.bin').open('rb') as f:
            n, w, h = np.fromfile(f, '<u4', 3)
            f.seek(int(3*w*h), 1)
            vertices = np.fromfile(f, '<f4').reshape(n, 8)
        self.assertEqual(len(indices), len(ids))
        timeline = np.loadtxt(folder / 'motion.txt', dtype=str)
        hands = np.fromfile(folder / 'hands.frames', '<f4').reshape(len(timeline), 89, 3, 4)
        self.assertTrue(np.isfinite(hands).all())
        frames = np.fromfile(folder / 'joints.frames', '<f4').reshape(len(timeline), -1, 3, 4)
        offset = 0
        for action, name, gun, arm, stride in sidearms.CLIPS[source] + list(hand_signals.clips(pkg, source)):
            if 'postfire' in name.lower():
                action = 'postfire'
            self.assertEqual(pkg.properties(arm)[0]['SequenceName'], name)
            duration, rotations, locations, _ = sidearms.sample_tracks(
                pkg, gun, name, bones, stride, sockets=True)
            count = len(rotations)
            rows = timeline[offset:offset + count]
            self.assertTrue(np.all(rows[:, 0] == action))
            np.testing.assert_allclose(rows[:, 1].astype(float), np.linspace(0, duration, count), atol=1e-6)
            for i in (0, count // 2, count - 1):
                r, t = rotations[i], locations[i]
                mirror = sidearms.MIRROR
                rotation = r[root] @ mirror @ bind[0][root].T @ mirror
                location = t[root] - rotation @ mirror @ bind[1][root]
                expected = sidearms.pose(table, points, bind, r, t, rotation, location)[indices]
                m = frames[offset + i, ids]
                actual = np.einsum('ijk,ik->ij', m[:, :, :3], vertices[:, :3]) + m[:, :, 3]
                np.testing.assert_allclose(actual, expected, atol=.0001)
            offset += count
        self.assertEqual(offset, len(timeline))


if __name__ == '__main__':
    unittest.main()
