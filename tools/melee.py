#!/usr/bin/env python3
"""Export Combat Knife, Tiger Stripe and Axe from the local SA2 packages."""
from pathlib import Path
from tempfile import TemporaryDirectory

import numpy as np
from PIL import Image

if __package__:
    from . import ak47, level, loadout_audio, locomotion, models, secondary, sfx, sidearms, ui
else:
    import ak47, level, loadout_audio, locomotion, models, secondary, sfx, sidearms, ui


# Keep this order synchronized with the actor's movement/ACT1 bank.
# Animation package suffix, LOD0 path, weapon export, attachment, inventory image and kill-log sprite.
MELEE = {
    'CombatKnife': ('CombatKnife', 'Knife_Combat/Knife_CombatKnife', 14, 15, 14, 112),
    'TigerStripe': ('Tigerstripe', 'Knife_TigerStripe/Knife_TigerStripe', 15, 16, 108, None),
    'Axe': ('AxeKnife', 'Knife_AxeKnife/Knife_Axeknife', 21, 23, 13, 114),
}


def clips(pkg, combined):
    sequences = {}
    for i, obj in pkg.exports.items():
        if obj.kind == 'AnimSequence':
            name = pkg.properties(i)[0]['SequenceName']
            sequences.setdefault(name, []).append(i)
    for key in ('idle', 'select', 'fire1', 'fire2', 'postfire', 'go', 'bk', 'no', 'ok', 'hold'):
        if key == 'postfire' and pkg.stem != 'Anim_PC_FP_Tigerstripe':
            continue
        name, = [n for n in sequences if n.lower().startswith('fp_' + key + '_')]
        if combined:
            weapon, = sequences[name]
            hands = weapon
        else:
            weapon, hands = sequences[name]
            if not pkg.exports[pkg.exports[hands].outer].name.endswith('_Arms'):
                raise ValueError(f'Wrong paired motion in {name}')
        yield 'fire' if key == 'fire1' else key, name, weapon, hands, 10 if key == 'idle' else 1


def first_person(archive, name, out):
    source, mesh, *_ = MELEE[name]
    path = '- weapons and components/' + mesh + '_000_L0.psk'
    table = models.chunks(archive.read(path))
    bones = models.skeleton(table)
    weights = models.records(table, 'RAWWEIGHTS', '<f4,<u4,<u4')
    helper = list(bones['f0']).index(b'Bone001')
    if set(weights['f2']) != {helper} or not np.allclose(weights['f0'], 1):
        raise ValueError(f'Expected a rigid blade for {name}')
    batches = list(models.mesh(archive, path))
    models.write(archive, out / 'weapon.bin', [batches])
    count = sum(len(v) for _, v in batches)
    (out / 'joints.bin').write_bytes(bytes([1]) * count)
    pkg = models.Package(next(models.SOURCE.rglob(f'Anim_PC_FP_{source}.upk')))
    combined = name == 'Axe'
    # The axe PSK shares its first 89 bones with the arms. animate() inserts
    # that hierarchy for combined sequences and exports just the two weapon joints.
    if bones['f3'][helper] != 0 or bones['f0'][0] != b'World_Dummy':
        raise ValueError(f'Unknown grip in {name}')
    ak47.animate(archive, out, bones[[0, helper]], pkg, clips(pkg, combined), {1}, combined=combined)
    frames = len((out / 'motion.txt').read_text().splitlines())
    print(name, frames, 'frames,', count, 'vertices', flush=True)


def audio(name, out):
    _, _, index, attachment, *_ = MELEE[name]
    pkg = models.Package(next(models.SOURCE.rglob(f'SA2Weapon_{name}.upk')))
    banks = {file.stem.lower(): file for file in (models.SOURCE / 'SA2_Snd').rglob('*.upk')}

    def export(key, cue, variants=1):
        bank = models.Package(banks[cue.split('.')[0].lower()])
        waves = loadout_audio.cue_waves(bank, cue)
        if len(waves) != variants:
            raise ValueError(f'Unexpected number of variants in {cue}')
        for i, wave in enumerate(waves, 1):
            suffix = str(i) if key in ('slash', 'stab') else ''
            sfx.save(out / (key + suffix + '.wav'), sfx.sound(bank, wave))

    equip = loadout_audio.tagged(pkg, index, 'EquipAnimData')
    export('equip', pkg.path(equip['Sound']))
    actions = loadout_audio.tagged(pkg, index, 'FireAnimData', array=True)
    remote = pkg.properties(attachment)[0]
    for i, (key, count) in enumerate((('slash', 3), ('stab', 2))):
        cue = pkg.path(actions[i]['Sound'])
        # Tiger Stripe's local classic samples are distinct from the remote
        # attachment's Gurkha samples, which already ship with the core pack.
        export(key, cue, 1 if name == 'TigerStripe' else count)
        classic = cue if name == 'TigerStripe' else pkg.path(remote['FireSound3PSA1Style' + ('[1]' if i else '')])
        export('sa1-' + key, classic)


def icons(out):
    inventory = models.Package(models.SOURCE / 'UI/SA2WeaponImages.upk')
    hud = models.Package(models.SOURCE / 'UI/SA2HUD.upk')
    movie = 'SA2HUD_KillLog'
    sprites = ui.Sprites(hud, movie)
    shapes = {ui.u16(data): data for kind, data in ui.gfx_tags(hud, movie) if kind == 2}
    (out / 'inventory').mkdir()
    for name, (_, _, _, _, image, sprite) in MELEE.items():
        ui.save(out / 'inventory', 'weapon-' + name.lower(), ui.texture(inventory, 'WeaponImage_' + str(image)))
        if sprite is None:
            canvas = ui.unpacked(hud, 'Knife_Tigerstripe_nopack').crop((0, 0, 112, 40))
        else:
            bits = ui.Bits(shapes[sprite + 1][2:])
            n = bits.get(5)
            x, right, y, bottom = (bits.get(n, True) // 20 for _ in range(4))
            canvas = Image.new('RGBA', (112, 40))
            icon = sprites[sprite].resize((right - x, bottom - y), Image.Resampling.LANCZOS)
            canvas.alpha_composite(icon, (x, y))
        ui.save(out, 'kill-' + name, canvas)


def attacks():
    pkg = models.Package(models.SOURCE / secondary.ARCH / 'WeaponAttachmentProperties/WeaponAttachmentProperties.upk')
    result = {}
    for slot, weapon in enumerate(MELEE):
        index, = [i for i, obj in pkg.exports.items() if obj.name == 'WAProp_Melee_' + weapon]
        for entry, in level._array(pkg.properties(index)[0]['AnimationInfos'], 'i'):
            parent = pkg.exports[entry].archetype
            values = pkg.properties(entry)[0]
            mode = values.get('Mode') or pkg.properties(parent)[0].get('Mode')
            if mode not in ('EACTION_FIRING', 'EACTION_FIRING_ALT'):
                continue
            for row in loadout_audio.tagged(pkg, entry, 'StateInfos', array=True):
                data = secondary.substruct(pkg, entry, row['Info'])
                key = slot * 4 + 2 * (mode == 'EACTION_FIRING_ALT') + (row['State'] == 'EAStateCrouched')
                result[key] = (data['AnimName'], data['BlendTime'], data['Rate'])
    if set(result) != set(range(12)):
        raise ValueError('Incomplete third-person melee actions')
    return result


def third_person(archive, out):
    actions = attacks()
    for gender in ('Male', 'Female'):
        pkg = secondary.third_person(models.SOURCE, gender)
        for key in sidearms.FAMILIES:
            if not key.startswith(gender[0].lower()):
                continue
            rig = sidearms.body_model(archive, models.SOURCE, key, gender, pkg)
            path = out / 'movement' / sidearms.family_path(key, 'soldier').with_suffix('.melee')
            path.parent.mkdir(parents=True, exist_ok=True)
            locomotion.write_actions(path, pkg, rig, actions)
            print(key, path.stat().st_size, 'bytes', flush=True)


def build(archive, target):
    target.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=target) as temporary:
        root = Path(temporary)
        for weapon in MELEE:
            out = root / 'melee' / weapon
            out.mkdir(parents=True)
            first_person(archive, weapon, out)
            audio(weapon, out)
        icons(root)
        third_person(archive, root)
        for source in root.rglob('*'):
            if source.is_file() and source.name != 'hands.txt':
                destination = target / source.relative_to(root)
                destination.parent.mkdir(parents=True, exist_ok=True)
                source.replace(destination)


if __name__ == '__main__':
    with ak47.source() as archive:
        build(archive, models.ROOT / 'build/assets')
