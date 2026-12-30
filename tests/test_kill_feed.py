"""Check the original KillLog timelines against the HUD playback assumptions."""
from pathlib import Path
from struct import unpack_from
from tempfile import TemporaryDirectory
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import menu_details, models, ui


def timeline(sprite):
    pos, frame = 4, 1
    while pos < len(sprite):
        kind, size = divmod(ui.u16(sprite, pos), 64)
        pos += 2
        if size == 63:
            size, = unpack_from('<I', sprite, pos)
            pos += 4
        if pos + size > len(sprite):
            raise ValueError('Truncated sprite')
        yield frame, kind, sprite[pos:pos + size]
        pos += size
        if kind == 1:
            frame += 1


@unittest.skipUnless((models.SOURCE / 'UI/SA2HUD.upk').is_file(), 'Extract game content first')
class KillFeed(unittest.TestCase):
    def test_hit_feedback(self):
        hud = ui.Package(models.SOURCE / 'UI/SA2HUD.upk')
        attack = {ui.u16(d): d for k, d in ui.gfx_tags(hud, 'SA2HUD_AttackEnemy') if k == 39}
        labels = [(frame, d.rstrip(b'\0')) for frame, k, d in timeline(attack[22]) if k == 43]
        self.assertEqual(labels, [(1, b'active'), (11, b'out'), (21, b'off')])
        damage = list(ui.gfx_tags(hud, 'SA2HUD_HitDamage'))
        self.assertEqual(sum(k == 26 and ui.u16(d, 3) == 9 for k, d in damage), 4)
        self.assertEqual([ui.u16(d, 2) for k, d in damage if k == 39 and ui.u16(d) == 9], [45])
        with TemporaryDirectory() as temp:
            out = Path(temp)
            menu_details.combat(hud, out)
            ui.kill_icons(hud, out)
            self.assertEqual(unpack_from('<II', (out/'hit-body.rgba').read_bytes()), (194, 455))
            self.assertEqual(unpack_from('<II', (out/'hit-infinite.rgba').read_bytes()), (74, 36))
            for name in ('AK103', 'Dragunov', 'Famas', 'KSG12', 'M249', 'M870', 'P90', 'PSG1',
                         'SSG69', 'WinchesterM73', 'Anaconda', 'B93R', 'DesertEagle'):
                pixels = (out/f'kill-{name}.rgba').read_bytes()
                self.assertEqual(unpack_from('<II', pixels), (112, 40))
                self.assertTrue(any(pixels[11::4]))

    def test_movie(self):
        hud = ui.Package(models.SOURCE / 'UI/SA2HUD.upk')
        data = hud.properties(64)[0]['RawData']
        self.assertEqual(ui.u16(data, 12 + (5 + 4 * (data[12] >> 3) + 7) // 8), 30 * 256)
        sprites = {ui.u16(d): d for k, d in ui.gfx_tags(hud, 'SA2HUD_KillLog') if k == 39}
        self.assertEqual(ui.u16(sprites[162], 2), 28)
        labels = [(frame, data.rstrip(b'\0')) for frame, kind, data in timeline(sprites[162]) if kind == 43]
        self.assertEqual(labels, [(1, b'normal'), (15, b'focus')])
        rows = [d for _, k, d in timeline(sprites[163]) if k == 26 and ui.u16(d, 3) == 162]
        self.assertEqual(len(rows), 5)
        for index, row in enumerate(rows):
            matrix = ui.Bits(row[5:])
            self.assertEqual(matrix.get(2), 0)
            n = matrix.get(5)
            self.assertEqual((matrix.get(n, True), matrix.get(n, True)), (0, 800 * index))
        labels = {frame: d.rstrip(b'\0') for frame, k, d in timeline(sprites[85]) if k == 43}
        self.assertEqual((labels[1], labels[12]), (b'headShot', b'wallshot'))
        self.assertIn(82, ui.Sprites(hud, 'SA2HUD_KillLog').rects)


if __name__ == '__main__':
    unittest.main()
