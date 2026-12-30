#!/usr/bin/env python3
"""Inspect SA2 secondary actions and export the missing third-person Gurkha poses."""

import argparse
import json
from pathlib import Path
from struct import unpack_from
from tempfile import TemporaryDirectory

import numpy as np

if __package__:
    from . import characters, level, loadout_audio, models, scripts, sidearms, ui
else:
    import characters
    import level
    import loadout_audio
    import models
    import scripts
    import sidearms
    import ui


ARCH = Path('Archetypes/AT_Original')
KNIFE = '- weapons and components/Knife_Gurkha/Knife_Gurkha_000_L0.psk'
# Uniform decimation skips peak swing poses. Preserve keys 11 and 22 on the
# double slash and both keys 13 and 14 on the faster alternate strike.
SAMPLES = {
    'EACTION_FIRING': (0, 2, 4, 6, 8, 10, 11, 14, 16, 18, 21, 22, 25, 27, 29, 31, 33, 35, 37, 39),
    'EACTION_FIRING_ALT': (0, 2, 4, 6, 8, 10, 13, 14, 17, 19, 21, 23, 25, 27, 29, 31),
}


def substruct(pkg, index, data):
    entry = pkg.exports[index]
    pos = pkg.data.index(data, entry.offset, entry.offset + entry.size)
    props, end = pkg.tags(pos, pos + len(data))
    if end != pos + len(data):
        raise ValueError(f'Unexpected nested data in {pkg.path(index)}')
    return props


def knife_actions(content):
    pkg = level.Package(content / ARCH / 'WeaponAttachmentProperties/WeaponAttachmentProperties.upk')
    index, = [i for i, obj in pkg.exports.items() if obj.name == 'WAProp_Melee_Gurkha']
    rows = level._array(pkg.properties(index)[0]['AnimationInfos'], 'i')
    actions = {}
    for i, in rows:
        ref = pkg.exports[i].archetype
        mode = pkg.properties(ref)[0].get('Mode')
        if mode not in SAMPLES:
            continue
        for row in loadout_audio.tagged(pkg, i, 'StateInfos', array=True):
            data = substruct(pkg, i, row['Info'])
            key = (mode == 'EACTION_FIRING_ALT', row['State'] == 'EAStateCrouched')
            actions[key] = dict(action=mode, state=row['State'], export=i, sequence=data['AnimName'],
                                blend=data['BlendTime'], samples=len(SAMPLES[mode]))
    if len(actions) != 4:
        raise ValueError('Expected Gurkha primary and alternate animations for both stances')
    return [actions[key] for key in sorted(actions)]


def knife_clips(pkg, gender, actions):
    for action in actions:
        name = action['sequence']
        i, = [i for i, e in pkg.exports.items()
              if e.kind == 'AnimSequence' and pkg.properties(i)[0]['SequenceName'] == name]
        data = pkg.properties(i)[0]
        (base,), = level._array(data['AdditiveBasePoseAnimSeq'], 'i')
        (target,), = level._array(data['AdditiveTargetPoseAnimSeq'], 'i')
        ready = sidearms.BODY_CLIPS['Gurkha'][1][gender][2 if action['state'] == 'EAStateCrouched' else 0]
        if not data['bIsAdditive'] or data['NumFrames'] != 2 * action['samples']:
            raise ValueError(f'Unexpected Gurkha track layout in {name}')
        yield dict(action, additive=i, base=base, target=target, ready=ready,
                   frames=data['NumFrames'], seconds=data['SequenceLength'])


def local_tracks(pkg, index, bones):
    """Undo parent composition on the validated UE3 track decoder's output."""
    name = pkg.properties(index)[0]['SequenceName']
    _, r, t = models.raw_tracks(pkg, index, name, bones)
    parents = bones['f3'][1:]
    inv = r[:, parents].transpose(0, 1, 3, 2)
    t[:, 1:] = (inv @ (t[:, 1:] - t[:, parents])[..., None])[..., 0]
    r[:, 1:] = inv @ r[:, 1:]
    return r, t


def attack_poses(pkg, bones, clip):
    """Check the additive transform against its full target, then apply to the ready stance."""
    dr, dt = local_tracks(pkg, clip['additive'], bones)
    br, bt = local_tracks(pkg, clip['base'], bones)
    tr, tt = local_tracks(pkg, clip['target'], bones)
    if (not np.allclose(dr @ br[0], tr, rtol=0, atol=1e-6) or
            not np.allclose(dt + bt[0], tt, rtol=0, atol=1e-5)):
        raise ValueError(f"Failed to reproduce the original target for {clip['sequence']}")
    ready_r, ready_t = local_tracks(pkg, clip['ready'], bones)
    # The crouched additive base is the moving stance. Use the crouched ready pose
    # to match our existing stationary lower body. Keep both animation endpoints.
    rows = list(SAMPLES[clip['action']])
    r, t = dr[rows] @ ready_r[0], dt[rows] + ready_t[0]
    for i, parent in enumerate(bones['f3']):
        if i:
            t[:, i] = t[:, parent] + (r[:, parent] @ t[:, i, :, None])[..., 0]
            r[:, i] = r[:, parent] @ r[:, i]
    return zip(r, t, strict=True)


def export_body(pkg, clips, rig, knife, filename):
    bones, helper, socket, parts, order = rig
    filename.parent.mkdir(parents=True, exist_ok=True)
    with filename.open('wb') as stream:
        for clip in clips:
            for r, t in attack_poses(pkg, bones, clip):
                posed = {path: sidearms.skin_body(part, r, t) for path, part in parts.items()}
                vertices = [posed[path][ids] for path, ids in order]
                weapon_r = r[helper] @ socket[:, :3]
                weapon_t = t[helper] + r[helper] @ socket[:, 3]
                vertices.append(knife @ weapon_r.T + weapon_t)
                frame = np.concatenate(vertices).astype('<f4')
                if not np.isfinite(frame).all():
                    raise ValueError('Non-finite Gurkha attack pose')
                stream.write(frame.tobytes())


def third_person(content, gender):
    return level.Package(content / characters.ANIMS / ('Anim_PC_TP_' + gender) /
                         f'Anim_PC_Third_{gender}.upk')


def build(archive_path, content, out, families=None):
    actions = knife_actions(content)
    out.mkdir(parents=True, exist_ok=True)
    with models.source(archive_path) as archive, TemporaryDirectory(dir=out) as tmp:
        knife, = [batch[:, :3] for _, batch in models.mesh(archive, KNIFE)]
        if len(knife) != 5922:
            raise ValueError('Unexpected Gurkha geometry')
        for gender in ('Male', 'Female'):
            keys = [k for k in sidearms.FAMILIES if k.startswith(gender[0].lower())
                    and (not families or k in families)]
            if not keys:
                continue
            pkg = third_person(content, gender)
            clips = list(knife_clips(pkg, gender, actions))
            for key in keys:
                rig = sidearms.body_model(archive, content, key, gender, pkg)
                filename = sidearms.family_path(key, 'soldier')
                export_body(pkg, clips, rig, knife, Path(tmp) / filename)
                print(filename, sum(clip['samples'] for clip in clips), 'frames', flush=True)
        for file in Path(tmp).rglob('*.frames'):
            target = out / file.relative_to(tmp)
            target.parent.mkdir(parents=True, exist_ok=True)
            file.replace(target)


def names(package, raw):
    return [package.names[index] for index, _ in level._array(raw, 'ii')]


def weapon_defaults(game):
    """Follow the actual CDO archetype references, including cross-package imports."""
    defaults = {}
    for name in ('SA2Game', 'SA2GameWeapon'):
        package = level.Package(game / 'Script' / (name + '.u'))
        defaults.update({e.name: (package, i) for i, e in package.exports.items()
                         if e.name.startswith('Default__SA2Weap') or e.name == 'Default__SA2SecureWeapon'})
    return defaults


def weapon_profile(package, index, defaults):
    obj = package.exports[index]
    result = dict(source=package.stem, export=index, name=obj.name, chain=[])
    chain = [(package, index)]
    name = 'Default__' + obj.kind
    while name in defaults:
        p, i = defaults[name]
        if (p, i) in chain:
            raise ValueError(f'Circular archetype reference in {name}')
        chain.append((p, i))
        result['chain'].append([p.stem, i, name])
        name = p.path(p.exports[i].archetype).split('.')[-1]
    for p, i in chain:
        props = p.properties(i)[0]
        for key in ('ZoomedFireMode', 'FiringStatesArray', 'WeaponFireTypes', 'FireModeTypes'):
            if key in props and key not in result:
                result[key] = names(p, props[key])
        for key in ('Sight', 'ZoomInSound', 'ZoomOutSound', 'ScopeImage'):
            if key in props and key not in result:
                result[key] = p.path(props[key])
        if 'ZoomedTargetFOV' in props and 'ZoomedTargetFOV' not in result:
            result['ZoomedTargetFOV'] = [v for v, in level._array(props['ZoomedTargetFOV'], 'f')]
        if 'PrecisionSightStats' in props and 'profiles' not in result:
            result['profiles'] = []
            for data in loadout_audio.tagged(p, i, 'PrecisionSightStats', array=True):
                row = {k: data[k] for k in ('WorldFOV', 'FOV', 'FireFOV', 'SwitchDuration',
                                            'HideBoneTime', 'BobRate')}
                row['HideBoneNames'] = names(p, data['HideBoneNames'])
                row['StartInterp'] = substruct(p, i, data['StartInterp'])
                result['profiles'].append(row)
    props = package.properties(index)[0]
    if 'FireAnimData' in props:
        result['fire'] = [dict(sequence=data['WeaponAnimName'], duration=data['Duration'])
                          for data in loadout_audio.tagged(package, index, 'FireAnimData', array=True)]
    return result


def inventory(content, defaults):
    classes = {'SA2Weap' + c for c in ('Rifle', 'Pistol', 'Melee', 'Machinegun',
                                        'SubMachinegun', 'Sniper', 'Shotgun')}
    for file in sorted((content / ARCH / 'Weapons').glob('SA2Weapon_*.upk')):
        package = level.Package(file)
        for i, obj in package.exports.items():
            if obj.kind.split('_')[0] not in classes:
                continue
            if not obj.name.startswith('SA2Weap') or 'Attachment' in obj.kind:
                continue
            yield weapon_profile(package, i, defaults)


def socket_inventory(pkg):
    return [dict(export=i, mesh=pkg.exports[e.outer].name, **pkg.properties(i)[0])
            for i, e in pkg.exports.items() if e.kind == 'SkeletalMeshSocket']


def m4_parts(content):
    pkg = level.Package(content / ARCH / 'Weapons/SA2Weapon_M4A1.upk')
    base = pkg.properties(127)[0]
    assets = content / 'Weapon/Weapon_Original'
    combined = {}
    for key in ('Body1', 'Body2', 'Barrel', 'Magazine'):
        i = base[key]
        mesh, = loadout_audio.tagged(pkg, i, 'Meshes', array=True)
        package, name = pkg.path(mesh['Mesh1P']).split('.')
        part = level.Package(assets / 'Weapon_Asset/AR/AR_M4A1' / package[:-3] / (package + '.upk'))
        combined[key] = dict(export=i, mesh=name, sockets=[s['SocketName'] for s in socket_inventory(part)
                                                          if s['mesh'] == name])
    override, = loadout_audio.tagged(pkg, base['Body1'], 'OverrideInfo', array=True)
    body = pkg.exports[base['Body1']]
    meshes = override['Meshes']
    offset = pkg.data.index(meshes, body.offset, body.offset + body.size)
    rail = pkg.tags(offset + 4, offset + len(meshes))[0]['Mesh1P']
    dot = level.Package(assets / 'Parts_Asset/DotSight/DotSight_00.upk')
    sets = level.Package(content / ARCH / 'Weapons/SA2WeaponSet_M4A1.upk')
    variants = {}
    for i, e in sets.exports.items():
        if e.kind == 'SA2PartSet':
            parts = [sets.path(v) for k, v in sets.properties(i)[0].items() if k.startswith('Meshes')]
            variants[e.name] = [v for v in parts if '_Sight_' in v]
    return dict(stock=combined, override=names(pkg, override['Types']), rail=pkg.path(rail),
                optic_sockets=socket_inventory(dot), sets=variants)


def controls_and_reticles(game, content):
    pkg = level.Package(game / 'Script/SA2Game.u')
    binding, = [data['Variable'] for data in loadout_audio.tagged(
        pkg, 24904, 'SystemSettingCommands', array=True) if data['Command'] == 'KEY UI_FSpecial1']
    options = level.Package(content / 'UI/SA2OptionCBT.upk')
    labels = [label for label in ('특수기능1', '특수기능2', '특수기능3', '정조준 옵션')
              if label.encode() in options.properties(5)[0]['RawData']]
    hud = level.Package(content / 'UI/SA2HUD.upk')
    movie = 'SA2HUD_CustomAim'
    sprites = ui.Sprites(hud, movie)
    root, = [data for kind, data in ui.gfx_tags(hud, movie) if kind == 39 and ui.u16(data) == 18]
    reticles = {}
    for key, label in ((2, 'ACOG_Aim'), (6, 'Comp_Aim'), (10, 'EOtech_Aim'), (14, 'reflex_Aim')):
        if label.encode() not in root:
            raise ValueError(f'Missing HUD reticle {label}')
        reticles[label] = dict(subimage=key, bounds=sprites.rects[key][1])
    return dict(binding=binding, labels=labels, reticles=reticles)


def evidence(game):
    content = game / 'Content/SA-RE'
    actions = knife_actions(content)
    profiles = list(inventory(content, weapon_defaults(game)))
    knife = level.Package(content / ARCH / 'Weapons/SA2Weapon_Gurkha.upk')
    clips = {gender: list(knife_clips(third_person(content, gender), gender, actions))
             for gender in ('Male', 'Female')}
    return dict(controls=controls_and_reticles(game, content), m4_parts=m4_parts(content),
                gurkha=loadout_audio.settings(knife, 23), body_clips=clips, weapons=profiles)


if __name__ == '__main__':
    nested = models.ROOT / 'work/second' / models.ASSETS
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game', type=Path, default=scripts.DEFAULT_PACKAGE.parents[1])
    parser.add_argument('--inspect', action='store_true', help='Print local JSON evidence without writing')
    parser.add_argument('--archive', type=Path, default=nested if nested.is_file()
                        else models.ROOT / 'Sudden Attack 2.zip')
    parser.add_argument('--out', type=Path, default=models.ROOT / 'build/assets/secondary')
    parser.add_argument('--family', choices=sidearms.FAMILIES, action='append')
    args = parser.parse_args()
    if args.inspect:
        print(json.dumps(evidence(args.game), indent=2, ensure_ascii=False))
    else:
        build(args.archive, args.game / 'Content/SA-RE', args.out, args.family)
