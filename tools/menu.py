#!/usr/bin/env python3
"""Extract static menu artwork from the local SA2 client without executing its movies."""

import argparse
from pathlib import Path
from struct import unpack_from

from PIL import Image, ImageChops

if __package__:
    from .ui import Package, Sprites, gfx_tags, save, stretch_x, texture, u16
else:
    from ui import Package, Sprites, gfx_tags, save, stretch_x, texture, u16


# SA2_Map_Kit image IDs for the 614 x 346 preview and 682 x 269 room banner.
MAPS = {
    'provence': (201, 70), 'mansion': (202, 71), 'salvatore': (203, 72),
    'radarsite': (204, 73), 'duo': (205, 74), 'castletown': (206, 75),
    'waterfall': (207, 76), 'mgarden': (208, 83), 'stormvill': (209, 77),
    'asupply': (210, 78), '3supply': (211, 82), 'crosscounter': (212, 81),
    'nigerdelta': (213, 79), 'warehouse': (214, 80), 'wavedefence': (235, 84),
}

# SA2ChaImgKit sprite 25, matched to family frames in SA2HUD_HPAndAmmo sprite 37.
CHARACTERS = {
    'm_red01': 18, 'm_blue01': 16, 'm_red02': 17, 'm_blue02': 15,
    'm_red03': 2, 'm_blue03': 1, 'f_red01': 14, 'f_blue01': 13,
    'f_red02': 12, 'f_blue02': 11, 'f_red03': 10, 'f_blue03': 9,
    'f_red04': 8, 'f_blue04': 7, 'f_red05': 6, 'f_blue05': 5,
    'f_red06': 4, 'f_blue06': 3, 'f_red07': 14, 'f_blue07': 13,
}


def named_sprites(pkg, movie):
    """Some 1009 tags include an export name before the filename."""
    sprites = Sprites(pkg, movie)
    for kind, tag in gfx_tags(pkg, movie):
        if kind != 1009 or u16(tag, 2) != 9:
            continue
        at = 11 + tag[10]
        filename = tag[at + 1:at + 1 + tag[at]].decode('ascii')
        sprites.pages[u16(tag)] = filename.removesuffix('.tga')
    return sprites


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


def buttons(pkg, out, names):
    for stem, source in names.items():
        save(out, stem, unpacked(pkg, source + '_nopack'))


def panel(image, width, height, grid):
    """Stretch the middle bands of a Scaleform scaling grid while preserving the corners."""
    left, right, top, bottom = grid
    swap = Image.Transpose.TRANSPOSE
    rows = stretch_x(image, width, left, right).transpose(swap)
    return stretch_x(rows, height, top, bottom).transpose(swap)


def lobby_images(ui, out):
    pkg = Package(ui / 'SA2LobbyCBT.upk')
    lobby = Sprites(pkg, 'SA2_OriginalLobby')
    for key, index in [('lobby', 444), ('customize', 446), ('earth', 448),
                       ('toolbar', 377), ('icon-options', 207), ('icon-credits', 192),
                       ('icon-swap', 437)]:
        save(out, key, lobby[index])
    save(out, 'vignette', panel(lobby[441], 1920, 1080, (575, 583, 298, 303)))
    buttons(pkg, out, {
        'play': 'normal_Btn_Up', 'play-over': 'normal_Btn_OVer',
        'popup': 'popup_Bg', 'dialog': 'nickName_Bg',
        'icon-battle': 'normal_Battle_Btn_Icon', 'icon-clan': 'mainBtnIconClan_Up',
        'icon-record': 'record_Btn_Icon', 'icon-ranking': 'ranking_Icon',
        'icon-storage': 'storageBtnIconUp', 'icon-shop': 'shopBtnIconUp',
        'icon-training': 'traningBtnIconUp', 'icon-exit': 'top_BackBtn_Up',
        'icon-tv': 'SATVIconUp', 'icon-event': 'eventIcon',
        'tab-clan': 'mainBtnClanUp', 'tab-clan-on': 'mainBtnClanSelect',
        'tab-battle': 'normal_Battle_Btn_Up', 'tab-battle-on': 'normal_Battle_Btn_Select',
    })
    rows = unpacked(pkg, 'roomList_Bg_nopack')
    save(out, 'room-list', stretch_x(rows, 1266, 17, 52))
    save(out, 'room-dialog', texture(pkg, 'roomOption_Bg'))


def options_images(ui, out):
    pkg = Package(ui / 'SA2OptionCBT.upk')
    options = Sprites(pkg, 'SA2_Options')
    frame = texture(pkg, 'SA2_Options_I4B').crop((0, 0, 257, 674))
    image = panel(frame, 722, 691, (197, 200, 92, 108))
    image.alpha_composite(options[78], (214, 19))
    save(out, 'options', image)
    save(out, 'options-reset', options[61])
    save(out, 'options-line', options[47])
    save(out, 'options-line-on', options[53])
    buttons(Package(ui / 'SA2Shared.upk'), out, {
        'ok': 'Ok_normal_Btn_Up', 'ok-over': 'Ok_normal_Btn_Over',
        'cancel': 'Cancle_normal_Btn_Up', 'cancel-over': 'Cancle_normal_Btn_Over',
        'back': 'back_Btn_Up', 'back-over': 'btnBackOver', 'tab': 'tabBtn_Normal',
    })


def room_images(ui, out):
    pkg = Package(ui / 'SA2Room.upk')
    room = Sprites(pkg, 'SA2Room')
    frame = unpacked(pkg, 'Room_BG_nopack').crop((0, 0, 185, 365))
    background = panel(frame, 952, 974, (90, 100, 150, 180))
    background.alpha_composite(unpacked(pkg, 'optionListBg_nopack'), (716, 81))
    row = unpacked(pkg, 'listLine_nopack').crop((0, 0, 444, 54))
    for x, header in ((31, 159), (478, 146)):
        background.alpha_composite(room[header], (x, 359))
        for i in range(8):
            background.alpha_composite(row, (x, 410 + i*55))
    save(out, 'room', background)
    buttons(pkg, out, {
        'room-ready': 'ready_Btn_Up', 'room-start': 'readyIntrude_Btn_Up',
        'room-join': 'into_up', 'room-fix': 'fixBtnUp', 'room-fix-over': 'fixBtnOver',
        'room-tools': 'fixBtnIcon', 'close': 'btnclose', 'room-bot': 'bot_BG',
    })


def map_images(ui, out):
    maps = named_sprites(Package(ui / 'SA2Assets.upk'), 'SA2_Map_Kit')
    for key, (small, wide) in MAPS.items():
        preview = maps[small]
        if preview.size != (614, 346):  # Central Station only has a small card.
            preview = preview.resize((614, 346), Image.Resampling.LANCZOS)
        save(out, 'map-' + key, preview)
        save(out, 'banner-' + key, maps[wide])
    for key, image in [('lobby', Sprites(Package(ui / 'SA2LobbyCBT.upk'), 'SA2_OriginalLobby')[444]),
                       ('f5min', texture(Package(ui / 'MapLoading.upk'), 'First5Min_I2').crop((0, 0, 1920, 1080)))]:
        save(out, 'map-' + key, image.resize((614, 346), Image.Resampling.LANCZOS))
        save(out, 'banner-' + key, image.crop((0, 161, 1920, 919)).resize((682, 269), Image.Resampling.LANCZOS))
        if key == 'f5min':
            # The original logo is on black. Use its brightest channel for coverage.
            crop = image.crop((480, 384, 1440, 708)).convert('RGB')
            r, g, b = crop.split()
            alpha = ImageChops.lighter(ImageChops.lighter(r, g), b)
            save(out, 'logo', Image.merge('RGBa', (r, g, b, alpha)).convert('RGBA'))


def character_images(ui, out):
    chars = named_sprites(Package(ui / 'SA2ChaImgKit.upk'), 'sa2chaimgkit')
    for family, index in CHARACTERS.items():
        save(out, 'character-' + family, chars[index])
    buttons(Package(ui / 'SA2Item.upk'), out, {
        'card-red': 'characterList_Up_Red', 'card-blue': 'characterList_Up_Blue',
        'card-red-over': 'characterList_Over_Red', 'card-blue-over': 'characterList_Over_Blue',
        'card-selected': 'itemBtnSelected', 'item': 'itemBtn_Up',
    })


def build(root, out):
    out.mkdir(parents=True, exist_ok=True)
    ui = root / 'SA-RE/UI'
    with Image.open(root.parent / 'Splash/PC/Splash.bmp') as splash:
        save(out, 'splash', splash)
    lobby_images(ui, out)
    options_images(ui, out)
    room_images(ui, out)
    map_images(ui, out)
    character_images(ui, out)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=Path('work/SuddenAttack2/SA2Game/Content'))
    parser.add_argument('--output', type=Path, default=Path('build/assets/menu'))
    args = parser.parse_args()
    build(args.content, args.output)
