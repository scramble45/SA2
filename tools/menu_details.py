#!/usr/bin/env python3
"""Extract local SA2 menu, notification and respawn art without running the movies."""

import argparse
from pathlib import Path
from struct import unpack_from

from PIL import Image, ImageDraw

if __package__:
    from .menu import named_sprites, panel, unpacked
    from .ui import Bits, Package, gfx_tags, save, stretch_x, texture, u16
else:
    from menu import named_sprites, panel, unpacked
    from ui import Bits, Package, gfx_tags, save, stretch_x, texture, u16


def escape(hud, out):
    sprites = named_sprites(hud, 'SA2HUD_Menu')
    # Sprite 52 is at (633, 369) with a 1.0653 x 1.0651 stage transform.
    # Compose at local scale from (-594,-37), then apply that transform once.
    bg = Image.new('RGBA', (1802, 316))
    bg.alpha_composite(panel(sprites[29], 1802, 217, (102, 120, 6, 169)), (0, 0))
    # The lower strip is a black shape with alpha 127 and a 205/256 multiplier.
    bg.alpha_composite(Image.new('RGBA', (1802, 80), (0, 0, 0, 102)), (0, 236))
    for y in (200, 243):
        bg.alpha_composite(sprites[34], (640, y + 37))
    for icon, y in [(41, 197), (46, 240)]:
        bg.alpha_composite(sprites[icon], (673, y + 37))
    divider = sprites[45].resize((519, 2), Image.Resampling.BILINEAR)
    for y in (-1, 36, 72, 107, 144):
        bg.alpha_composite(divider, (644, y + 37))
    save(out, 'esc-bg', bg.resize((1920, 337), Image.Resampling.BILINEAR))

    # Only the over/down states of the original buttons have visible backplates.
    for key, image in [('esc-hover', 10), ('esc-leave-hover', 2)]:
        hover = stretch_x(sprites[image], 432, 88, 170)
        save(out, key, hover.resize((461, 36), Image.Resampling.BILINEAR))
    save(out, 'esc-track', panel(sprites[22], 254, 11, (11, 32, 2, 8)))
    save(out, 'esc-fill', stretch_x(sprites[25], 251, 4, 10))
    save(out, 'esc-thumb', sprites[18].resize((27, 27), Image.Resampling.BILINEAR))
    # Sprite 60 uses a separate 439 x 336 page. Keep the built-in outer margins.
    frame = texture(hud, 'SA2HUD_Menu_I35').crop((0, 0, 439, 336))
    save(out, 'esc-dialog', panel(frame, 600, 376, (212, 215, 158, 166)))


def respawn(hud, out):
    sprites = named_sprites(hud, 'SA2HUD_RespawnGauge')
    frame = texture(hud, 'SA2HUD_RespawnGauge_I4').crop((0, 0, 33, 24))
    # Use the final frame of each animated gauge. The HUD clips the bar to progress.
    for suffix, width, fill in [('', 520, 1), ('-locked', 502, 15)]:
        save(out, 'respawn-bg' + suffix, stretch_x(frame, width, 6, 26))
        save(out, 'respawn-bar' + suffix, stretch_x(sprites[fill], width - 4, 3, 19))
    save(out, 'respawn-key', sprites[23])
    save(out, 'respawn-warning', sprites[8])

    marks = named_sprites(hud, 'SA2HUD_KillDeathMark')
    save(out, 'death', marks[1])
    save(out, 'killed', marks[163])
    save(out, 'killed-flash', marks[160])
    # Grade sprite 142 has 68 frames. Frame 1 is grade_00.
    for grade in range(68):
        save(out, f'grade-{grade:02d}', marks[6 + 2 * grade])


def combat(hud, out):
    # AttackEnemy uses external images with 4-pixel texture block padding.
    # IDs 1–13 are the five named children of sprite 16, 17 is the body.
    names = {1: 'knife-vertical', 4: 'knife-horizontal', 7: 'bullet-small',
             10: 'bullet-medium', 13: 'bullet-large', 17: 'body'}
    for kind, data in gfx_tags(hud, 'SA2HUD_AttackEnemy'):
        if kind != 1009 or u16(data) not in names:
            continue
        width, height = unpack_from('<HH', data, 6)
        key = data[12:12+data[11]].decode('ascii').removesuffix('.tga')
        image = texture(hud, key)
        if not (0 <= image.width-width < 4 and 0 <= image.height-height < 4):
            raise ValueError(f'Unexpected AttackEnemy image bounds for {key}')
        save(out, 'hit-' + names.pop(u16(data)), image.crop((0, 0, width, height)))
    if names:
        raise ValueError(f'Missing AttackEnemy sprites {names}')
    save(out, 'hit-infinite', named_sprites(hud, 'SA2HUD_WeaponStat')[13])


def solid_shapes(hud, name):
    """First solid RGBA fill of each simple DefineShape3, in local movie coordinates."""
    for kind, data in gfx_tags(hud, name):
        if kind != 32:
            continue
        bits = Bits(data[2:])
        n = bits.get(5)
        for _ in range(4):
            bits.get(n)
        offset = 2 + (bits.pos + 7) // 8
        if data[offset:offset+2] == b'\x01\x00':
            yield u16(data), tuple(data[offset+2:offset+6])


def replace_weapon(hud, out):
    movie = 'SA2HUD_ReplaceWeapon'
    sprites = named_sprites(hud, movie)
    colors = dict(solid_shapes(hud, movie))
    # The key and underline are flat vector rectangles. Both grow to the left.
    save(out, 'replace-key', Image.new('RGBA', (30, 27), colors[6]))
    save(out, 'replace-line', Image.new('RGBA', (375, 5), colors[8]))
    # Sprite 35 uses a full-height background and ten rows. Slot labels and item
    # preset names are filled in from the player's inventory by UnrealScript.
    rows = Image.new('RGBA', (257, 272), colors[11])
    row = Image.new('RGBA', (253, 25), colors[14])
    row.alpha_composite(sprites[13], (8, 7))
    for y in (3, 30, 57, 84, 111, 138, 165, 192, 219, 245):
        rows.alpha_composite(row, (2, y))
    save(out, 'replace-list', rows)
    # In selected_up, shape 24 adds an orange outline and the checked state.
    selected = Image.new('RGBA', (254, 27), (0, 0, 0, 255))
    border = ImageDraw.Draw(selected)
    border.rectangle((0, 0, 253, 26), outline='#ff9900')
    border.line((0, 26, 253, 26), fill='#f9b606')
    selected.alpha_composite(sprites[23], (1, 1))
    save(out, 'replace-selected', selected)


def dialogs(ui, out):
    shared = Package(ui / 'SA2Shared.upk')
    kit = named_sprites(shared, 'SA2_Ui_Kit')
    frame = unpacked(shared, 'popup_Bg_White_nopack').crop((0, 0, 439, 336))
    save(out, 'dialog', panel(frame, 600, 376, (212, 215, 158, 166)))
    for name, index in [('close', 281), ('close-hover', 284), ('close-down', 286)]:
        save(out, name, kit[index])
    save(out, 'dropdown', unpacked(shared, 'dropdown_Up_nopack').crop((0, 0, 100, 27)))
    save(out, 'dropdown-hover', unpacked(shared, 'dropdown_Over_nopack').crop((0, 0, 100, 27)))

    options = Package(ui / 'SA2OptionCBT.upk')
    alert = named_sprites(options, 'SA2_Options')
    save(out, 'options-alert', stretch_x(frame, 617, 212, 215))
    for key, index in [('warning', 20), ('timer', 25), ('timer-ring', 27)]:
        save(out, 'options-' + key, alert[index])
    graphics = named_sprites(options, 'SA2_Options_Graphic')
    for key, index in [('heading', 32), ('label', 22), ('rule', 19), ('thumb', 6),
                       ('track', 10), ('fill', 13), ('slider', 17), ('value', 28)]:
        save(out, 'options-' + key, graphics[index])

    room = Package(ui / 'SA2Room.upk')
    sprites = named_sprites(room, 'SA2Room')
    save(out, 'room-swap', sprites[404])
    save(out, 'room-swap-hover', sprites[406])
    save(out, 'room-cancel', unpacked(room, 'readyCancle_Btn_Up_nopack'))


def build(content, out):
    out.mkdir(parents=True, exist_ok=True)
    ui = content / 'SA-RE/UI'
    hud = Package(ui / 'SA2HUD.upk')
    # Scaleform sprite IDs are hexadecimal in the exported texture names.
    for index in (1, 4, 7, 9, 15, 19, 26, 29, 32, 36, 40, 44, 48, 52, 56, 60, 64, 68, 72, 75, 79, 83, 104):
        name = f'SA2HUD_KillEvent_I{index:X}'
        try:
            image = unpacked(hud, name)
        except ValueError:
            image = texture(hud, name)
        save(out, f'kill-event-{index}', image)
    escape(hud, out)
    respawn(hud, out)
    combat(hud, out)
    replace_weapon(hud, out)
    dialogs(ui, out)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=Path('work/SuddenAttack2/SA2Game/Content'))
    parser.add_argument('--output', type=Path, default=Path('build/assets/menu-details'))
    args = parser.parse_args()
    build(args.content, args.output)
