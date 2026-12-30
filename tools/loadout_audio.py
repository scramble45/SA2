#!/usr/bin/env python3
"""Extract the supplied loadout effects and inspect the original weapon settings."""
import argparse
from functools import lru_cache
import json
from pathlib import Path
from struct import unpack_from

import numpy as np

if __package__:
    from . import level, sfx
else:
    import level
    import sfx


ROOT = Path(__file__).resolve().parents[1]


def tagged(package, index, key, *, array=False):
    """Read a tagged struct or array inside the named export property."""
    entry = package.exports[index]
    payload = package.properties(index)[0][key]
    pos = package.data.index(payload, entry.offset, entry.offset + entry.size)
    end = pos + len(payload)
    count = 1
    if array:
        count, = unpack_from('<I', payload)
        pos += 4
    items = []
    for _ in range(count):
        fields, pos = package.tags(pos, end)
        items.append(fields)
    if pos != end:
        raise ValueError(f'Unexpected {key} layout in {package.path(index)}')
    return items if array else items[0]


def settings(p, index):
    props, _ = p.properties(index)

    def animation(data):
        out = dict(sequence=data['ArmAnimName'], seconds=data['Duration'])
        if data.get('Sound'):
            out['cue'] = p.path(data['Sound'])
        return out

    def animations(key):
        return [animation(d) for d in tagged(p, index, key, array=True)]

    def floats(key):
        return [v for v, in level._array(props[key], 'f')]

    result = dict(source=p.path(index), export=index, range=unpack_from('<f', props['WeaponRange'], 4)[0],
                  damage=floats('InstantHitDamage'), fire=animations('FireAnimData'),
                  equip=animation(tagged(p, index, 'EquipAnimData')), put_down=props.get('PutDownTime'))
    if 'ReloadAnimData' in props:
        result.update(reload=animations('ReloadAnimData'), post=animation(tagged(p, index, 'PostFireAnimData')),
                      fire_modes=[p.names[n] for n, _ in level._array(props['FireModeTypes'], 'ii')]
                      if 'FireModeTypes' in props else None,
                      magazine=unpack_from('<i', props['MaxMagazineSize'], 4)[0],
                      capacity=unpack_from('<i', props['MaxAmmoCount'], 4)[0],
                      dry=p.path(props['EmptyClipSound']))
    else:
        result.update(contact=floats('ProcessIntantFireTimes'), second_delay=props['SecondFireInterval'])
    return result


def cue_sources(bank, path):
    """Walk the original cue graph. Retain distinct wave exports, including random variants."""
    source, name = path.split('.', 1)
    if bank.stem.casefold() != source.casefold():
        raise ValueError(f'{path} not in {bank.stem}')
    cue, = [i for i, obj in bank.exports.items() if obj.kind == 'SoundCue' and obj.name == name]

    def visit(index, depth):
        if not index:
            return
        if depth > 16:
            raise ValueError(f'Unexpected sound graph depth in {name}')
        if index < 0:
            # Magnum's distant shot is imported from the Anaconda bank.
            yield tuple(bank.path(index).split('.', 1))
            return
        node = bank.exports[index]
        if node.kind == 'SoundNodeWave':
            yield bank.stem, node.name
        else:
            children = bank.properties(index)[0]['ChildNodes']
            for child, in level._array(children, 'i'):
                yield from visit(child, depth+1)

    root = bank.properties(cue)[0]['FirstNode']
    return sorted(set(visit(root, 0)))


def cue_waves(bank, path):
    sources = cue_sources(bank, path)
    if any(source != bank.stem for source, _ in sources):
        raise ValueError(f'Cross-package cue requires cue_sources: {path}')
    return [wave for _, wave in sources]


def timed_clip(anim, bank, action, *, export=None, resolve_bank=None):
    """Place animation cues on the weapon clock. Keep overlapping tails."""
    sequence = action['sequence']
    index, = [i for i, obj in anim.exports.items()
              if (export is None or i == export) and obj.kind == 'AnimSequence' and anim.properties(i)[0]['SequenceName'] == sequence
              and 'Notifies' in anim.properties(i)[0]]
    length = anim.properties(index)[0]['SequenceLength']
    duration = action['seconds']
    parts = []
    frames = round(duration * sfx.RATE)
    for item in tagged(anim, index, 'Notifies', array=True):
        notify = item['Notify']
        when = item['Time'] * duration / length
        if anim.exports[notify].kind == 'SA2AnimNotify_Reloaded':
            print(f'{sequence} reload notification at {when:.6f} s')
            continue
        if anim.exports[notify].kind == 'SA2AnimNotify_ShellEject':
            continue
        cue = anim.path(anim.properties(notify)[0]['SoundCue'])
        # The CM901's mechanical cues are interleaved with rattles from
        # the M4A1 and M16 banks on the same notification track.
        if resolve_bank:
            # Some PSG1 notifications import individual Dragunov waves.
            (package, wave), = cue_sources(resolve_bank(cue.split('.')[0]), cue)
            source = resolve_bank(package)
        else:
            source = bank
            wave, = cue_waves(source, cue)
        decoded = np.frombuffer(sfx.sound(source, wave), '<i2').reshape(-1, 2)
        start = round(when * sfx.RATE)
        frames = max(frames, start + len(decoded))
        parts.append((start, decoded))
    if not parts:
        raise ValueError(f'Missing sound notifications for {sequence}')
    pcm = np.zeros((frames, 2), dtype=np.int32)
    for start, decoded in parts:
        pcm[start:start+len(decoded)] += decoded
    peak = np.abs(pcm).max()
    if peak > 32767:
        pcm = np.rint(pcm * (32767 / peak))
    return pcm.astype('<i2').tobytes()


def build(content, output, inspect=False):
    root = content / 'SA-RE'
    weapons = root / 'Archetypes/AT_Original/Weapons'
    usp = settings(level.Package(weapons / 'SA2Weapon_USP45.upk'), 25)
    knife = settings(level.Package(weapons / 'SA2Weapon_Gurkha.upk'), 23)
    magnum = settings(level.Package(weapons / 'SA2Weapon_Magnum.upk'), 16)
    smg = settings(level.Package(weapons / 'SA2Weapon_MP5.upk'), 119)
    rifle_cm = level.Package(weapons / 'SA2Weapon_CM901.upk')
    cm = settings(rifle_cm, 94)
    if inspect:
        print(json.dumps([usp, knife, magnum, smg, cm], indent=2))
        return

    files = {p.stem.casefold(): p for p in (root / 'SA2_Snd/Snd_Original').rglob('*.upk')}

    @lru_cache(maxsize=4)
    def bank(key):
        return level.Package(files[key.casefold()])

    out = output / 'audio'
    out.mkdir(parents=True, exist_ok=True)
    manifest = []

    def write(key, package, name, pcm):
        sfx.save(out / (key+'.wav'), pcm)
        manifest.append(f'{key} {package.stem} {name}')

    def emit(keys, cue):
        package = bank(cue.split('.')[0])
        waves = cue_waves(package, cue)
        if len(keys) != len(waves):
            raise ValueError(f'Unexpected wave count for {cue}')
        for key, name in zip(keys, waves):
            write(key, package, name, sfx.sound(package, name))

    emit(['usp-shot'], usp['fire'][0]['cue'])
    emit(['usp-dry'], usp['dry'])
    pistol = bank('sa2_weapon_usp45')
    for name in cue_waves(pistol, 'SA2_Weapon_USP45.SA2_Weapon_PT_USP45_Fire_3p_Cue'):
        key = 'usp-far' if '_far_' in name else 'usp-near'
        write(key, pistol, name, sfx.sound(pistol, name))
    anim = level.Package(next((root / 'Animation/Anim_Original').rglob('Anim_PC_FP_USP45.upk')))
    for key, action in [('usp-equip', usp['equip']), ('usp-reload', usp['reload'][0]),
                        ('usp-empty-reload', usp['reload'][1])]:
        write(key, pistol, action['sequence'], timed_clip(anim, pistol, action))

    emit(['knife-equip'], knife['equip']['cue'])
    emit(['knife-slash1', 'knife-slash2', 'knife-slash3'], knife['fire'][0]['cue'])
    emit(['knife-stab1', 'knife-stab2'], knife['fire'][1]['cue'])
    for key, suffix, count in [('hit', 'hit', 4), ('hurt', 'Damaged', 3), ('head', 'HeadShot', 2)]:
        emit([f'knife-{key}{i+1}' for i in range(count)], f'SA2_Char_Hit.SA2_Char_Hit_Knife_{suffix}_Random_Cue')
    ak = bank('sa2_weapon_ak')
    rifle = level.Package(weapons / 'SA2Weapon_AK47.upk')
    fire = tagged(rifle, 134, 'FireAnimData', array=True)[0]
    emit(['ak-shot1', 'ak-shot2'], rifle.path(fire['Sound']))
    emit(['ak-near1', 'ak-near2', 'ak-near3', 'ak-far'], 'sa2_weapon_ak.SA2_Weapon_AR_AK47_fire_3p_Cue')
    anim = level.Package(next((root / 'Animation/Anim_Original').rglob('Anim_PC_FP_AK47.upk')))
    reloads = tagged(rifle, 134, 'ReloadAnimData', array=True)
    for key, export, clip in [('ak-equip', 101, tagged(rifle, 134, 'EquipAnimData')),
                              ('ak-reload', 103, reloads[0]), ('ak-empty-reload', 102, reloads[1])]:
        action = dict(sequence=clip['ArmAnimName'], seconds=clip['Duration'])
        write(key, ak, action['sequence'], timed_clip(anim, ak, action, export=export))
    m16 = bank('sa2_weapon_m16')
    rifle = level.Package(weapons / 'SA2Weapon_M16.upk')
    fire = tagged(rifle, 21, 'FireAnimData', array=True)[0]
    emit(['m16-shot'], rifle.path(fire['Sound']))
    for name in cue_waves(m16, 'sa2_weapon_m16.SA2_Weapon_AR_M16_fire_3p_Cue'):
        key = 'm16-far' if '_far_' in name.lower() else 'm16-near'
        write(key, m16, name, sfx.sound(m16, name))
    anim = level.Package(next((root / 'Animation/Anim_Original').rglob('Anim_PC_FP_M16.upk')))
    reloads = tagged(rifle, 21, 'ReloadAnimData', array=True)
    for key, export, clip in [('m16-equip', 47, tagged(rifle, 21, 'EquipAnimData')),
                              ('m16-reload', 37, reloads[0]), ('m16-empty-reload', 48, reloads[1])]:
        action = dict(sequence=clip['ArmAnimName'], seconds=clip['Duration'])
        write(key, m16, action['sequence'], timed_clip(anim, m16, action, export=export))
    trg = bank('sa2_weapon_trg')
    rifle = level.Package(weapons / 'SA2Weapon_TRG21.upk')
    spec = settings(rifle, 117)
    emit(['trg-shot'], spec['fire'][0]['cue'])
    emit(['trg-dry'], spec['dry'])
    emit(['trg-near', 'trg-far'], trg.path(68))
    for key, field in [('trg-in', 'ZoomInSound'), ('trg-out', 'ZoomOutSound')]:
        emit([key], rifle.path(rifle.properties(117)[0][field]))
    anim = level.Package(next((root / 'Animation/Anim_Original').rglob('Anim_PC_FP_TRG21.upk')))
    for key, export, action in [('trg-equip', 47, spec['equip']), ('trg-bolt', 57, spec['fire'][0]),
                                ('trg-reload', 56, spec['reload'][0]), ('trg-empty-reload', 51, spec['reload'][1])]:
        write(key, trg, action['sequence'], timed_clip(anim, trg, action, export=export))
    emit(['magnum-shot'], magnum['fire'][0]['cue'])
    emit(['magnum-dry'], magnum['dry'])
    revolver = bank('sa2_weapon_magnum')
    for source, name in cue_sources(revolver, revolver.path(7)):
        package = bank(source)
        key = 'magnum-far' if '_far_' in name.lower() else 'magnum-near'
        write(key, package, name, sfx.sound(package, name))
    anim = level.Package(next((root / 'Animation/Anim_Original').rglob('Anim_PC_FP_Magnum.upk')))
    if magnum['reload'][0] != magnum['reload'][1]:
        raise ValueError('Expected a shared Magnum reload')
    for key, export, action in [('magnum-equip', 29, magnum['equip']), ('magnum-reload', 37, magnum['reload'][0])]:
        write(key, revolver, action['sequence'], timed_clip(anim, revolver, action, export=export))
    mp5 = bank('sa2_weapon_mp5')
    emit(['mp5-shot'], smg['fire'][0]['cue'])
    emit(['mp5-dry'], smg['dry'])
    emit(['mp5-near', 'mp5-far'], mp5.path(14))
    emit(['mp5-lobby'], mp5.path(15))
    anim = level.Package(next((root / 'Animation/Anim_Original').rglob('Anim_PC_FP_MP5.upk')))
    for key, export, action in [('mp5-equip', 72, smg['equip']), ('mp5-reload', 74, smg['reload'][0]),
                                ('mp5-empty-reload', 73, smg['reload'][1])]:
        write(key, mp5, action['sequence'], timed_clip(anim, mp5, action, export=export))
    cm901 = bank('sa2_weapon_cm901')
    emit(['cm901-shot'], cm['fire'][0]['cue'])
    emit(['cm901-dry'], cm['dry'])
    emit(['cm901-near', 'cm901-far'], rifle_cm.path(rifle_cm.properties(97)[0]['FireSound3P']))
    anim = level.Package(next((root / 'Animation/Anim_Original').rglob('Anim_PC_FP_CM901.upk')))
    for key, export, action in [('cm901-equip', 90, cm['equip']), ('cm901-reload', 93, cm['reload'][0]),
                                ('cm901-empty-reload', 94, cm['reload'][1])]:
        write(key, cm901, action['sequence'], timed_clip(anim, cm901, action, export=export, resolve_bank=bank))
    if len(manifest) != 68 or len({row.split()[0] for row in manifest}) != len(manifest):
        raise ValueError('Unexpected loadout clip set')
    (out / 'loadout.txt').write_text('\n'.join(manifest)+'\n', encoding='ascii')
    print(f'Exported {len(manifest)} stereo effects to {out}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=level.DEFAULT_MAP.parents[2])
    parser.add_argument('--output', type=Path, default=ROOT / 'build/assets')
    parser.add_argument('--inspect', action='store_true', help='print original settings without decoding audio')
    args = parser.parse_args()
    build(args.content, args.output, args.inspect)
