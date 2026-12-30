"""Verify the original AK47 geometry and synchronized first-person clips."""
from collections import Counter
from pathlib import Path
from tempfile import TemporaryDirectory
import sys
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.ak47 import build, hand_rigs, source
from tools import g400, models, precision


class AK47(unittest.TestCase):
    def test_cm901_reflex(self):
        def crosses_axis(file, eye):
            with file.open('rb') as stream:
                while header := stream.read(models.BATCH.size):
                    count, width, height = models.BATCH.unpack(header)
                    stream.seek(width * height * 3, 1)
                    vertices = np.fromfile(stream, '<f4', count * 8).reshape(-1, 3, 8)
                    xyz = vertices[:, :, :3] + eye
                    y, z = xyz[:, :, 1], xyz[:, :, 2]
                    # The aiming ray intersects triangles that contain the
                    # camera axis after projection onto the YZ plane.
                    side = y * np.roll(z, 1, axis=1) - z * np.roll(y, 1, axis=1)
                    inside = (side > 0).all(axis=1) | (side < 0).all(axis=1)
                    yield bool(np.any(inside & (xyz[:, :, 0] > 0).all(axis=1)))

        with TemporaryDirectory() as folder, source() as archive:
            out = Path(folder) / 'CM901'
            build(archive, out, 'CM901')
            precision.build(models.SOURCE, out.parent)
            eye = np.loadtxt(out / 'sight.txt')
            self.assertEqual(list(crosses_axis(out / 'weapon.bin', eye)), [False] * 4)
            self.assertEqual(list(crosses_axis(out / 'sight.bin', eye)), [False, True, False])
            library = precision.warehouse.Library(models.SOURCE)
            attachments = ('DotSight_00.DotSight_002', 'Lasersight_00.LaserSight_000')
            with (out / 'sight.bin').open('rb') as stream:
                for base in (attachments[0], None, attachments[1]):
                    count, width, height = models.BATCH.unpack(stream.read(models.BATCH.size))
                    rgb = stream.read(width * height * 3)
                    if base:
                        image = library.pixels(base + '_CD_002', 1024)
                        self.assertEqual(rgb, image.convert('RGB').tobytes())
                    stream.seek(count * 32, 1)
            # The emitter is attached to the side module, not the reflex lens.
            with (out / 'metal.bin').open('rb') as stream:
                for size in (512, 256):
                    self.assertEqual(tuple(np.fromfile(stream, '<u4', 2)), (size, size))
                    stream.seek(size * size * 4, 1)
                self.assertEqual(stream.read(4), b'LS01')
                np.testing.assert_allclose(np.fromfile(stream, '<f4', 9),
                                           [26.733845, -1.983265, 8.509132, 80, 1.1,
                                            2.48368, .238797, .204627, .284794], atol=1e-5)
                mask = np.fromfile(stream, 'u1', 512 * 128).reshape(128, 512)
                self.assertGreater(mask[64, 0], 220)
                self.assertLess(mask[:, -32:].max(), 10)
                self.assertGreater(np.fromfile(stream, 'u1', 256 * 256).reshape(256, 256).std(), 20)
                self.assertEqual(stream.read(4), b'CS01')
                for base in attachments:
                    image = library.pixels(base + '_CS_002', 1024)
                    self.assertEqual(stream.read(image.width * image.height * 3), image.convert('RGB').tobytes())
                self.assertEqual(stream.read(1), b'')

    def test_full_rifles(self):
        with TemporaryDirectory() as folder, source() as archive:
            for rifle, frames, joints, vertices, post in [('M4A1', 566, 20, 30786, 60),
                                                          ('CM901', 566, 8, 30003, 60),
                                                          ('AK47', 524, 13, 30669, 35)]:
                out = Path(folder) / rifle
                build(archive, out, rifle, full=True)
                actions = Counter(row.split()[0] for row in (out / 'motion.txt').read_text().splitlines())
                self.assertEqual(actions['postfire'], post)
                self.assertEqual(actions['idle'], 241)
                self.assertEqual(sum(actions.values()), frames)
                ids = np.fromfile(out / 'joints.bin', 'u1')
                self.assertEqual(len(ids), vertices)
                self.assertLess(ids.max(), joints)
                pose = np.fromfile(out / 'joints.frames', '<f4').reshape(frames, joints, 3, 4)
                hands = np.fromfile(out / 'hands.frames', '<f4').reshape(frames, 89, 3, 4)
                self.assertTrue(np.isfinite(hands).all() and np.isfinite(pose).all())
                if rifle == 'M4A1':
                    self.assertEqual(set(ids), {1, 3, 5, 7, *range(8, 20)})
                    self.assertGreater(np.ptp(pose[:, 3, 0, 3]), 5)
                    self.assertGreater(np.ptp(pose[:, 5, 2, 3]), 24)
                    lo = np.minimum(pose[:, 5], pose[:, 7])[:, None]
                    hi = np.maximum(pose[:, 5], pose[:, 7])[:, None]
                    self.assertTrue(np.all((pose[:, 8:] >= lo - 1e-5) & (pose[:, 8:] <= hi + 1e-5)))

    def test_mp5(self):
        with TemporaryDirectory() as folder, source() as archive:
            out = Path(folder)
            build(archive, out, 'MP5')
            actions = [line.split()[0] for line in (out / 'motion.txt').read_text().splitlines()]
            self.assertEqual(Counter(actions), dict(idle=241, fire=11, reload=88, reload1=96,
                                                    select=26, postfire=60))
            ids = np.fromfile(out / 'joints.bin', 'u1')
            self.assertEqual((len(ids), set(ids)), (29925, {1, 3, 5, 7, 9}))
            self.assertEqual((out/'weapon.bin').stat().st_size - (out/'held.bin').stat().st_size,
                             int((ids == 7).sum()) * 32)
            for name, count in [('hands', 89), ('joints', 10)]:
                pose = np.fromfile(out / (name + '.frames'), '<f4').reshape(522, count, 3, 4)
                self.assertTrue(np.isfinite(pose).all())
                self.assertTrue(np.allclose(np.linalg.det(pose[..., :3]), 1, atol=.001))
            # UE3's FName suffix 1 is the seated magazine, suffix 2 is the spare.
            self.assertLess(np.linalg.norm(pose[0, 9, :, 3]), .01)
            self.assertGreater(np.linalg.norm(pose[0, 7, :, 3]), 30)
            self.assertGreater(np.ptp(pose[252:340, 9, 2, 3]), 10)

    def test_m16(self):
        with TemporaryDirectory() as folder, source() as archive:
            out = Path(folder)
            build(archive, out, 'M16')
            actions = [line.split()[0] for line in (out / 'motion.txt').read_text().splitlines()]
            self.assertEqual(Counter(actions), dict(idle=241, fire=11, reload=110, reload1=103,
                                                    select=34, postfire=60))
            ids = np.fromfile(out / 'joints.bin', 'u1')
            self.assertEqual(len(ids), 9907 * 3)
            self.assertEqual(set(ids), {1, 2, 4})
            for name, count in [('hands', 89), ('joints', 5)]:
                data = np.fromfile(out / (name + '.frames'), '<f4').reshape(len(actions), count, 3, 4)
                self.assertTrue(np.isfinite(data).all())
                self.assertTrue(np.allclose(np.linalg.det(data[..., :3]), 1, atol=.001))

    def test_g400(self):
        with TemporaryDirectory() as folder, source() as archive:
            out = Path(folder)
            g400.build(archive, out)
            actions = [line.split()[0] for line in (out / 'motion.txt').read_text().splitlines()]
            self.assertEqual(Counter(actions), dict(select=19, idle=301, pull=26, held=11, throw=17))
            hands = np.fromfile(out / 'hands.frames', '<f4').reshape(374, 89, 3, 4)
            self.assertTrue(np.isfinite(hands).all())
            ids = np.fromfile(out / 'joints.bin', 'u1')
            self.assertEqual(len(ids), 6834)
            self.assertEqual(set(ids), {1, 3, 4, 6, 7, 8})
            m = np.fromfile(out / 'joints.frames', '<f4').reshape(374, 9, 3, 4)
            self.assertTrue(np.allclose(m[:, 8], (128*m[:, 6] + 127*m[:, 7])/255, atol=1e-5))
            # The clip moves the pin away and parks it offscreen after extraction.
            pull = m[np.array(actions) == 'pull']
            self.assertLess(np.linalg.norm(pull[0, 3, :, 3]), 1)
            self.assertGreater(np.linalg.norm(pull[-1, 3, :, 3]), 5000)
            self.assertTrue(np.allclose(hands[18], hands[19], atol=.001))

    def test_conversion(self):
        with TemporaryDirectory() as folder, source() as archive:
            out = Path(folder)
            build(archive, out)
            hand_rigs(archive, out)
            self.assertEqual(len(list(out.glob('*.rig'))), 18)
            actions = [line.split()[0] for line in (out / 'motion.txt').read_text().splitlines()]
            self.assertEqual(Counter(actions), dict(idle=25, fire=11, reload=51, reload1=51, select=35))
            self.assertEqual((out / 'joints.bin').stat().st_size, 10223 * 3)
            hands = (out / 'hands.txt').read_text().splitlines()
            self.assertEqual(len(set(hands)), 89)
            for name, count in [('hands', 89), ('joints', 13)]:
                data = np.fromfile(out / (name + '.frames'), '<f4').reshape(len(actions), count, 3, 4)
                self.assertTrue(np.allclose(np.linalg.det(data[..., :3]), 1, atol=.001))
            for joint in (3, 4):
                self.assertGreater(np.ptp(data[:, joint, 2, 3]), 60)


if __name__ == '__main__':
    unittest.main()
