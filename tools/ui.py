#!/usr/bin/env python3
"""Read SA2's local UE3/Scaleform HUD sprites and embedded Agency FB outlines."""

import argparse
from pathlib import Path
from struct import pack, unpack_from

from PIL import Image, ImageChops, ImageDraw

if __package__:
    from .level import Package
else:
    from level import Package


def u16(data, pos=0):
    return unpack_from('<H', data, pos)[0]


def gfx_tags(pkg, name):
    """Read top-level tags only. Never execute any ActionScript."""
    index, = [i for i, e in pkg.exports.items() if e.kind == 'SwfMovie' and e.name == name]
    data = pkg.properties(index)[0]['RawData']
    if data[4:7] != b'GFX' or unpack_from('<I', data, 8)[0] != len(data) - 4:
        raise ValueError(f'Unsupported Scaleform format for {name}')
    # Uncompressed GFX header, bit-packed movie bounds, frame rate, frame count.
    pos = 12 + (5 + 4 * (data[12] >> 3) + 7) // 8 + 4
    while pos + 2 <= len(data):
        record = u16(data, pos)
        pos += 2
        kind, size = divmod(record, 64)
        if not kind:
            return
        if size == 63:
            size, = unpack_from('<I', data, pos)
            pos += 4
        if pos + size > len(data):
            raise ValueError(f'Truncated Scaleform tag in {name}')
        yield kind, data[pos:pos+size]
        pos += size
    raise ValueError(f'Missing movie terminator in {name}')


def texture(pkg, name):
    index, = [i for i, e in pkg.exports.items() if e.kind == 'Texture2D' and e.name == name]
    props, pos = pkg.properties(index)
    pos += 16 + unpack_from('<I', pkg.data, pos + 8)[0]  # skip source art
    mips, flags, count, size, start = unpack_from('<5I', pkg.data, pos)
    end = start + size
    entry = pkg.exports[index]
    if not mips or flags or count != size or start != pos + 20 or end + 8 > entry.offset + entry.size:
        raise ValueError(f'Unsupported mip layout for {name}')
    width, height = unpack_from('<II', pkg.data, end)
    codec = {'PF_DXT1': 1, 'PF_DXT5': 3}[props['Format']]
    if size != width * height // (2 if codec == 1 else 1):
        raise ValueError(f'Unexpected mip size for {name}')
    return Image.frombytes('RGBA', (width, height), pkg.data[start:end], 'bcn', codec)


def unpacked(pkg, name):
    """Read a lossless, uncompressed UI texture, stored in little-endian BGRA order."""
    index, = [i for i, e in pkg.exports.items() if e.kind == 'Texture2D' and e.name == name]
    entry = pkg.exports[index]
    props, pos = pkg.properties(index)
    pos += 16 + unpack_from('<I', pkg.data, pos + 8)[0]
    mips, flags, count, size, start = unpack_from('<5I', pkg.data, pos)
    end = start + size
    if (props['Format'] != 'PF_A8R8G8B8' or not mips or flags or count != size
            or start != pos + 20 or end + 8 > entry.offset + entry.size):
        raise ValueError(f'Unexpected menu texture layout for {name}')
    w, h = unpack_from('<II', pkg.data, end)
    if (w, h) != (props['SizeX'], props['SizeY']) or size != 4*w*h:
        raise ValueError(f'Invalid texture dimensions for {name}')
    return Image.frombytes('RGBA', (w, h), pkg.data[start:end], 'raw', 'BGRA')


class Sprites:
    """Resolve DefineSubImage (1008) references via DefineExternalImage2 (1009)."""

    def __init__(self, pkg, movie):
        self.pkg = pkg
        self.images = {}
        self.pages = {}
        self.rects = {}
        for kind, data in gfx_tags(pkg, movie):
            if kind == 1009 and u16(data, 2) == 9:
                length = data[11]
                self.pages[u16(data)] = data[12:12+length].decode('ascii').removesuffix('.tga')
            if kind == 1008:
                index, page, *rect = unpack_from('<6H', data)
                self.rects[index] = page, rect

    def __getitem__(self, index):
        page, rect = self.rects[index]
        if page not in self.images:
            self.images[page] = texture(self.pkg, self.pages[page])
        atlas = self.images[page]
        x, y, right, bottom = rect
        if not (x < right <= atlas.width and y < bottom <= atlas.height):
            raise ValueError(f'Invalid subimage bounds for {index}')
        return atlas.crop(rect)


class Bits:
    def __init__(self, data):
        self.data = data
        self.pos = 0

    def get(self, n, signed=False):
        value = 0
        for _ in range(n):
            byte, bit = divmod(self.pos, 8)
            self.pos += 1
            value = (value << 1) | ((self.data[byte] >> (7-bit)) & 1)
        if signed and n and value & (1 << (n - 1)):
            value -= 1 << n
        return value


def contours(data):
    """Decode a DefineFont3 SHAPE in twentieths of a 1024-unit em."""
    r = Bits(data)
    fill, line = r.get(4), r.get(4)
    x = y = 0
    points = []
    while True:
        if r.get(1) == 0:
            flags = r.get(5)
            if not flags:
                if points:
                    yield points
                return
            if flags & 16:
                raise ValueError('Unexpected style table in font')
            if flags & 1:
                if points:
                    yield points
                n = r.get(5)
                x, y = r.get(n, True), r.get(n, True)
                points = [(x, y)]
            if flags & 2:
                r.get(fill)
            if flags & 4:
                r.get(fill)
            if flags & 8:
                r.get(line)
            continue

        straight, n = r.get(1), r.get(4) + 2
        if straight:
            if r.get(1):
                x += r.get(n, True)
                y += r.get(n, True)
            elif r.get(1):
                y += r.get(n, True)
            else:
                x += r.get(n, True)
            points.append((x, y))
        else:
            cx, cy = x + r.get(n, True), y + r.get(n, True)
            ex, ey = cx + r.get(n, True), cy + r.get(n, True)
            for i in range(1, 13):
                t = i / 12
                a, b, c = (1-t)**2, 2*t*(1-t), t*t
                points.append((a*x + b*cx + c*ex, a*y + b*cy + c*ey))
            x, y = ex, ey


def agency(pkg):
    font = next(tag for kind, tag in gfx_tags(pkg, 'gfxfontlib')
                if kind == 75 and tag[5:5+tag[4]].rstrip(b'\0') == b'Agency FB')
    if font[2] & 0x8c != 0x8c:
        raise ValueError('Expected wide offsets, wide codes and layout in Agency FB')
    start = 7 + font[4]
    n = u16(font, start - 2)
    offsets = unpack_from(f'<{n+1}I', font, start)
    codes = start + offsets[-1]
    lookup = {code: i for i, code in enumerate(unpack_from(f'<{n}H', font, codes))}
    advances = unpack_from(f'<{n}h', font, codes + 2*n + 6)
    atlas = Image.new('L', (1024, 384))
    widths = bytearray(96)
    ss = 6  # supersample outlines, then filter before the GPU samples the atlas
    scale = 44 / 20480
    for slot, code in enumerate(range(32, 127)):
        i = lookup[code]
        widths[slot] = round(advances[i] * scale)
        glyph = Image.new('1', (64*ss, 64*ss))
        for path in contours(font[start+offsets[i]:start+offsets[i+1]]):
            contour = Image.new('1', glyph.size)
            coords = [(round((3 + x*scale)*ss), round((47 + y*scale)*ss)) for x, y in path]
            if len(coords) > 2:
                ImageDraw.Draw(contour).polygon(coords, fill=1)
                glyph = ImageChops.logical_xor(glyph, contour)
        atlas.paste(glyph.convert('L').resize((64, 64), Image.Resampling.LANCZOS),
                    (64 * (slot % 16), 64 * (slot // 16)))
    return atlas, widths


def radio_waves(out, radar):
    # Sprite 106 replaces RGB with a constant cyan and retains source alpha.
    # Export white coverage so the runtime tint reproduces the color transform.
    for i, index in enumerate((88, 91, 94)):
        image = Image.new('RGBA', radar[index].size, 'white')
        image.putalpha(radar[index].getchannel('A'))
        save(out, f'radio-{i}', image)


def save(out, name, image):
    path = out / (name + '.rgba')
    path.write_bytes(pack('<II', *image.size) + image.convert('RGBA').tobytes())
    print(path, *image.size)


def health(sprites, team, atlas, widths, image=None):
    # SA2HUD_HPAndAmmo sprite 56, frame 1, local origin (0, 881).
    panel = Image.new('RGBA', (296, 199))
    red = team == 'red'
    portrait = sprites[image if image and image > 0 else (1 if red else 3)]
    size = tuple(round(x*.7) for x in portrait.size)
    if image != -1:
        panel.alpha_composite(portrait.resize(size, Image.Resampling.LANCZOS), (13, 7) if red else (15, 9))
    panel.alpha_composite(sprites[38], (0, 88))
    for x in (3, 151):
        panel.alpha_composite(sprites[40], (x, 134))
        panel.alpha_composite(sprites[43], (x, 134))
    for x, label, color in [(7, 'HP', '#87b1ab'), (154, 'AP', '#9ba5b8')]:
        for ch in label:
            slot = ord(ch) - 32
            a, b = 64 * (slot % 16), 64 * (slot // 16)
            glyph = Image.new('RGBA', (44, 44), color)
            glyph.putalpha(atlas.crop((a, b, a+64, b+64)).resize((44, 44), Image.Resampling.LANCZOS))
            panel.alpha_composite(glyph, (x, 135))
            x += round(widths[slot]*30/44)
    return panel


def stretch_x(image, width, left, right):
    """Apply the horizontal part of a Scaleform scaling grid at unchanged height."""
    h = image.height
    middle = image.crop((left, 0, right, h))
    w = width - left - (image.width - right)
    output = Image.new('RGBA', (width, h))
    output.paste(image.crop((0, 0, left, h)))
    output.paste(middle.resize((w, h), Image.Resampling.BILINEAR), (left, 0))
    output.paste(image.crop((right, 0, image.width, h)), (left + w, 0))
    return output


def scoreboard(hud, sprites):
    # SA2HUD_Scoreboard sprite 146 at (436, 268). Keep the live text separate.
    panel = Image.new('RGBA', (1048, 544))
    title = texture(hud, 'SA2HUD_Scoreboard_I4').crop((0, 0, 826, 52))
    panel.alpha_composite(stretch_x(title, 1044, 417, 424), (2, 0))
    rows = texture(hud, 'SA2HUD_Scoreboard_I1').crop((0, 0, 16, 395))
    rows = stretch_x(rows, 519, 4, 12)
    rule = sprites[110].resize((1, 359))
    for x, color in ((4, '#ae3c3c'), (527, '#00ddfe')):
        panel.alpha_composite(rows, (x - 1, 75))
        # DefineShape2 records 28 and 36 contain solid vector header fills.
        panel.paste('black', (x, 76, x + 517, 108))
        panel.paste(color, (x, 76, x + 517, 78))
        for dx in (103, 248, 406):
            panel.alpha_composite(rule, (x + (2 if x == 4 else 0) + dx, 109))
        panel.alpha_composite(sprites[106], (x + 456, 475))
    return panel


def kill_icons(hud, out):
    # SA2HUD_KillLog sprite 152. DefineShape bounds are in twips.
    movie = 'SA2HUD_KillLog'
    sprites = Sprites(hud, movie)
    shapes = {u16(data): data for kind, data in gfx_tags(hud, movie) if kind == 2}
    # The SSG69 archetype's ItemName and frame 7 both use the label "Scout".
    for name, index in [('G400', 86), ('USP45', 88), ('DesertEagle', 90), ('TRG21', 92),
                        ('Dragunov', 94), ('SSG69', 96), ('M870', 98), ('M249', 100),
                        ('MP5', 102), ('AK47', 104), ('M4A1', 106), ('Famas', 108),
                        ('M16', 110), ('CM901', 116), ('Anaconda', 118), ('Gurkha', 120),
                        ('P90', 123), ('B93R', 125), ('AK103', 128), ('WinchesterM73', 142),
                        ('KSG12', 146), ('PSG1', 148)]:
        bits = Bits(shapes[index + 1][2:])
        n = bits.get(5)
        x, right, y, bottom = (bits.get(n, True) // 20 for _ in range(4))
        image = sprites[index]
        if name == 'M4A1':
            save(out, 'm4a1-icon', image)
        canvas = Image.new('RGBA', (112, 40))
        canvas.alpha_composite(image.resize((right - x, bottom - y), Image.Resampling.LANCZOS), (x, y))
        save(out, 'kill-' + name, canvas)
    # PlaceObject3 uses external image 32 directly for frame 54.
    save(out, 'kill-Magnum', unpacked(hud, 'Magnum_nopack').crop((0, 0, 112, 40)))
    save(out, 'kill-head', sprites[52])
    save(out, 'kill-wall', sprites[82])


def bomb_notice(hud, out):
    """Standalone external images in BombNotice retain DXT block padding."""
    target = out / 'bomb-notice'
    target.mkdir(parents=True, exist_ok=True)
    images = {1: 'device', 4: 'lamp', 29: 'colon', 33: 'zone', 36: 'glow'}
    images.update({8 + 2*i: str(i) for i in range(10)})
    for kind, data in gfx_tags(hud, 'SA2HUD_BombNotice'):
        if kind != 1009 or u16(data) not in images:
            continue
        width, height = unpack_from('<HH', data, 6)
        key = data[12:12+data[11]].decode('ascii').removesuffix('.tga')
        image = texture(hud, key)
        if not (0 <= image.width-width < 4 and 0 <= image.height-height < 4):
            raise ValueError(f'Unexpected BombNotice image bounds for {key}')
        save(target, images.pop(u16(data)), image.crop((0, 0, width, height)))
    if images:
        raise ValueError(f'Missing BombNotice images {images}')


def build(root, out):
    out.mkdir(parents=True, exist_ok=True)
    ui = root / 'SA-RE/UI'
    atlas, widths = agency(Package(ui / 'SA2Fonts.upk'))
    (out / 'agency.bin').write_bytes(widths + atlas.tobytes())
    white = Image.new('RGBA', atlas.size, 'white')
    white.putalpha(atlas)
    save(out, 'agency', white)
    save(out, 'loading', texture(Package(ui / 'MapLoading.upk'), 'WareHouse_I1').crop((0, 0, 1920, 1080)))

    hud = Package(ui / 'SA2HUD.upk')
    bomb_notice(hud, out)
    radar = Sprites(hud, 'SA2HUD_Radar')
    for name, index in [('minimap', 11), ('radar', 47), ('timer', 53), ('cone', 55),
                        ('teammate', 98), ('teammate-up', 100), ('teammate-down', 102),
                        ('teammate-dead', 104), ('overview', 111)]:
        save(out, name, radar[index])
    radio_waves(out, radar)
    score = Sprites(hud, 'SA2HUD_TopScoreBar')
    for name, index in [('score', 1), ('alive-blue', 27), ('alive-red', 30), ('dead', 24)]:
        save(out, name, score[index])
    board = Sprites(hud, 'SA2HUD_Scoreboard')
    save(out, 'scoreboard', scoreboard(hud, board))
    save(out, 'row-red', board[45])
    save(out, 'row-blue', board[113])
    hp = Sprites(hud, 'SA2HUD_HPAndAmmo')
    for name, index in [('red', 1), ('blue', 3)]:
        save(out, 'portrait-' + name, hp[index])
        save(out, 'health-' + name, health(hp, name, atlas, widths))

    # Matching normal portrait frames of SA2HUD_HPAndAmmo and SA2ChaImgKit.
    for key, pair in zip(['m02', 'm03', 'f01', 'f02', 'f03', 'f04', 'f05', 'f06'],
                         [(5, 7), (35, 33), (9, 11), (13, 15), (17, 19),
                          (21, 23), (25, 27), (29, 31)], strict=True):
        for team, index in zip(['red', 'blue'], pair):
            save(out, f'health-{key[0]}_{team}{key[1:]}', health(hp, team, atlas, widths, index))

    ammo = Sprites(hud, 'SA2HUD_WeaponStat')
    panel = ammo[5].resize((372, 181), Image.Resampling.LANCZOS)
    panel.alpha_composite(ammo[11], (251, 98))
    save(out, 'ammo', panel)
    kill_icons(hud, out)
    save(out, 'health-plain', health(hp, 'blue', atlas, widths, -1))
    sights = Sprites(hud, 'SA2HUD_Crosshair')
    save(out, 'crosshair', sights[17])
    for i, index in enumerate((7, 29, 50, 71)):
        for size in range(10 if i < 3 else 1):
            save(out, f'sight-{i}-{size}', sights[index + size * 2])
    save(out, 'damage', Sprites(hud, 'SA2HUD_HitDirection')[1])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=Path('work/SuddenAttack2/SA2Game/Content'))
    parser.add_argument('--output', type=Path, default=Path('build/assets'))
    args = parser.parse_args()
    build(args.content, args.output)
