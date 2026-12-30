#!/usr/bin/env python3
"""Build the original Scaleform lobby toolbar and storage panel from local SA2 packages."""

import argparse
from pathlib import Path

from PIL import Image

if __package__:
    from .menu import CHARACTERS, named_sprites, panel, unpacked
    from .ui import Package, save, texture
else:
    from menu import CHARACTERS, named_sprites, panel, unpacked
    from ui import Package, save, texture


def raw(package, name, width, height):
    """Trim UE3 padding to the original dimensions from DefineExternalImage2."""
    image = unpacked(package, name + '_nopack')
    if width > image.width or height > image.height:
        raise ValueError(f'Texture too small for {name}')
    return image.crop((0, 0, width, height))


def opacity(image, alpha):
    result = image.copy()
    result.putalpha(image.getchannel('A').point(lambda a: round(a * alpha / 256)))
    return result


def toolbar(ui, out):
    p = Package(ui / 'SA2LobbyCBT.upk')
    art = named_sprites(p, 'SA2_OriginalLobby')
    # MainToolBar, sprite 376. Keep the outer controls independent from the center group.
    common = Image.new('RGBA', (1920, 102))
    common.alpha_composite(art[377], (-3, 0))
    common.alpha_composite(raw(p, 'mainBtnClanUp', 146, 50), (814, 0))
    common.alpha_composite(raw(p, 'normal_Battle_Btn_Up', 146, 50), (960, 0))
    common.alpha_composite(opacity(art[340], 179), (881, 28))
    common.alpha_composite(opacity(art[315], 179), (988, 32))
    common.alpha_composite(opacity(raw(p, 'normal_Battle_Btn_Icon', 59, 55), 179), (988, 33))
    common.alpha_composite(unpacked(p, 'main_Btn_Line_nopack'), (817, -6))
    # The normal and selected icons use separate texture pages.
    for state, suffix in [('', ''), ('storage', '-storage'), ('shop', '-shop')]:
        stage = common.copy()
        for key, x, y, normal, selected, alpha in (
                ('shop', 635, 32, 'shopBtnIconUp', 'shopIconSelect', 256),
                ('storage', 740, 32, 'storageBtnIconUp', 'storageIconSelect', 205),
                ('clan', 1135, 31, 'clanBtnIconOver', 'clanIconSelect', 179),
                ('record', 1241, 31, 'record_Btn_Icon', 'recordIconSelect', 205)):
            icon = unpacked(p, (selected if state == key else normal) + '_nopack')
            if state == key:
                stage.alpha_composite(art[231], (x + (icon.width - 64) // 2, 21))
            else:
                icon = opacity(icon, alpha)
            stage.alpha_composite(icon, (x, y))
        save(out, 'toolbar' + suffix, stage)
    save(out, 'icon-clan', unpacked(p, 'clanBtnIconOver_nopack'))
    save(out, 'icon-ranking', art[280])


def portraits(ui, out):
    images = named_sprites(Package(ui / 'SA2ChaImgKit.upk'), 'sa2chaimgkit')
    # Sprite 44 uses the same named frames as the large portraits in sprite 25.
    # Its 18 individual portrait IDs are 25 above the corresponding large image IDs.
    offsets = {42: (23, 0), 40: (15, 0), 31: (-8, 0), 30: (-8, 0),
               29: (-5, 0), 28: (-5, 0), 27: (8, 1), 26: (6, 1)}
    for family, large in CHARACTERS.items():
        index = large + 25
        image = images[index]
        if index in (30, 31):
            image = image.resize(tuple(round(x * .98) for x in image.size), Image.Resampling.LANCZOS)
        dx, dy = offsets.get(index, (0, 0))
        # StorageListCharacter.itemImage is a transparent 280.35 x 153 rectangle.
        portrait = Image.new('RGBA', (280, 153))
        portrait.alpha_composite(image, (47 + dx, dy))
        save(out, 'portrait-' + family, portrait)


def actions(items, art, out):
    # Sprites 618 and 630 use adjacent halves of a pill-shaped button.
    for key, normal, over, icon, size, xy, disc in (
            ('use', 'storageBtnUp', 'storageBtnOVer', 'storageBtn_UseIcon_Up',
             (19, 16), (38, 24), (35, 20)),
            ('delete', 'btn_Left_Up', 'btn_Left_Over', 'storageBtn_DeleteIcon_Up',
             (17, 20), (29, 23), (25, 20))):
        for suffix, source in [('', normal), ('-hover', over)]:
            image = raw(items, source, 129, 64)
            image.alpha_composite(art[605], disc)
            image.alpha_composite(raw(items, icon, *size), xy)
            save(out, key + suffix, image.resize((165, 64), Image.Resampling.BILINEAR))


def slot_panel(items, art, out):
    # The expandable slot list is sprite 675. Use its last (fully opened) frame.
    frame = raw(items, 'slot_bg', 148, 199)
    save(out, 'slots', panel(frame, 437, 586, (8, 143, 36, 177)))
    save(out, 'slots-open', art[678])
    save(out, 'slots-open-hover', art[684])
    save(out, 'slots-close', art[692])
    save(out, 'slot', raw(items, 'slot_ItemSlot_Bg', 204, 114))
    save(out, 'slot-hover', raw(items, 'slot_ItemSlotWeaponOver_Bg', 207, 116))
    save(out, 'slot-on', raw(items, 'slot_ItemSlotWeaponSelect_Bg', 207, 116))
    save(out, 'slot-empty', art[648])


def inventory(ui, out):
    p = Package(ui / 'SA2Item.upk')
    art = named_sprites(p, 'SA2_Storage')
    shared = named_sprites(Package(ui / 'SA2Shared.upk'), 'SA2_Ui_Kit')
    # Sprite 708. Apply the two nested Y scales of the storage background.
    bg = raw(p, 'storage_Bg', 927, 925).resize((927, 923), Image.Resampling.BILINEAR)
    background = Image.new('RGBA', (927, 925))
    background.alpha_composite(bg)
    background.alpha_composite(raw(p, 'tabBg', 913, 84), (20, 14))
    save(out, 'panel', background)
    save(out, 'tab', raw(p, 'tabBtn_Normal', 202, 58))
    save(out, 'tab-first', art[590])
    for key, index in [('tab-on', 428), ('tab-first-on', 86), ('tab-hover', 431)]:
        save(out, key, shared[index].crop((0, 0, 202, 58)))
    save(out, 'filter-on', shared[50].resize((146, 50), Image.Resampling.BILINEAR))
    save(out, 'filter-line', shared[413].resize((146, 3), Image.Resampling.BILINEAR))
    save(out, 'equipped', art[111])
    save(out, 'equipped-glow', art[114])
    save(out, 'weapon', raw(p, 'itemList_Up', 288, 164))
    save(out, 'weapon-hover', raw(p, 'itemList_Over', 288, 164))
    # The detail pane places the same frame over either a video or the static backing.
    info = Image.new('RGBA', art[410].size)
    info.alpha_composite(art[406], (1, 1))
    info.alpha_composite(art[410])
    save(out, 'info', info)
    for key, index in [('info-red', 485), ('info-blue', 484)]:
        save(out, key, art[index].resize((611, 35), Image.Resampling.BILINEAR))
    side = texture(p, 'SA2_Storage_I11A').crop((0, 0, 22, 162))
    save(out, 'info-side', panel(side, 263, 239, (8, 11, 5, 154)))
    kit = Package(ui / 'SA2ItemKit.upk')
    for suffix, source in [('', 'Up'), ('-on', 'Select'), ('-hover', 'Over')]:
        tab = texture(kit, 'info_Tabbtn_' + source)
        save(out, 'info-tab' + suffix, tab.resize((128, 36), Image.Resampling.BILINEAR))
    actions(p, art, out)
    slot_panel(p, art, out)


def build(content, out):
    out.mkdir(parents=True, exist_ok=True)
    ui = content / 'SA-RE/UI'
    toolbar(ui, out)
    portraits(ui, out)
    inventory(ui, out)
    weapons = Package(ui / 'SA2WeaponImages.upk')
    # Names are the numeric storage image IDs. See docs/inventory.md for visual matches.
    for key, index in [('mp5', 9), ('trg21', 5), ('m16', 1), ('ak47', 2), ('m4a1', 3), ('usp45', 12), ('magnum', 22),
                       ('cm901', 23), ('deserteagle', 11), ('anaconda', 25), ('b93r', 28), ('gurkha', 24)]:
        save(out, 'weapon-' + key, texture(weapons, 'WeaponImage_' + str(index)))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=Path('work/SuddenAttack2/SA2Game/Content'))
    parser.add_argument('--output', type=Path, default=Path('build/assets/inventory'))
    args = parser.parse_args()
    build(args.content, args.output)
