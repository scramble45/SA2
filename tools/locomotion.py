#!/usr/bin/env python3
"""Export directional SA2 movement, jumping, vertical aim, drawing and reloading."""
import argparse
from pathlib import Path
from struct import pack, unpack, unpack_from
from tempfile import TemporaryDirectory

import numpy as np

if __package__:
    from . import level, loadout_audio, models, preview_poses, secondary, sidearms
else:
    import level, loadout_audio, models, preview_poses, secondary, sidearms

CATEGORIES = ('AR', 'PT', 'KN', 'GN', 'SMG', 'SR')
TYPES = ('EWAT_Default', 'EWAT_Pistol', 'EWAT_Knife', 'EWAT_SpecialWeapon',
         'EWAT_SubMachineGun', 'EWAT_SniperRifle')
DIRECTIONS = ('F', 'RF', 'R', 'RB', 'B', 'LB', 'L', 'LF')
MODES = ('Walk', 'Run', 'Sit')
STAGES = ('Start', 'Fall', 'PreLand', 'Land')
TREE = Path('Animation/AnimTree/AnimTree_Original/AnimTree_Third_Person.upk')


def sequences(pkg):
    """Select the active AnimSet. The archives also contain unused namesakes."""
    active = {}
    for i, entry in pkg.exports.items():
        if entry.kind != 'AnimSequence':
            continue
        parent = pkg.path(entry.outer).split('.')
        if parent[-2] != 'AnimSets':
            continue
        key = parent[-1], pkg.properties(i)[0]['SequenceName']
        if key in active:
            raise ValueError(f'Duplicate active sequence {key}')
        active[key] = i
    for category in CATEGORIES:
        group = 'Anim_PC_TP_' + category
        for mode in MODES:
            for direction in DIRECTIONS:
                name = f'M_{category}_{mode}_{direction}'
                yield name, active[group, name]
        for mode in ('Ready', 'Sit_Ready'):
            name = f'W_{mode}_{category}'
            yield name, active[group, name]
    for stem in ('M_Jump', 'M_F_jump', 'M_R_jump', 'M_B_jump', 'M_L_jump'):
        for stage in STAGES:
            name = f'{stem}_{stage}'
            yield name, active['Anim_PC_TP_Jump', name]


def nested_array(tree, index, data):
    entry = tree.exports[index]
    start = tree.data.index(data, entry.offset, entry.offset + entry.size)
    pos, end = start+4, start+len(data)
    for _ in range(unpack_from('<I', data)[0]):
        props, after = tree.tags(pos, end)
        yield props, pos, after
        pos = after
    if pos != end:
        raise ValueError(f'Invalid nested array in {tree.path(index)}')


def animation_tree(tree, gender, sequences):
    """Follow the gameplay tree, excluding similar Scenario and Lobby branches."""
    def nodes(kind):
        return [i for i, e in tree.exports.items()
                if e.kind == kind and f'.AT_TP_{gender}.' in tree.path(i)]

    def rows(i, prop):
        return loadout_audio.tagged(tree, i, prop, array=True)

    # Each direction node's children link the actual weapon sequences and
    # reference speeds. The original child order differs from angular order.
    links = set()
    speeds = np.zeros((len(TYPES), len(MODES), len(DIRECTIONS)), '<f4')
    for i in nodes('SA2Anim_ScaleRateByAnimType'):
        child, = rows(i, 'Children')
        for direction in rows(child['Anim'], 'Children'):
            names = {r['AnimType']: r['AnimName'] for r in rows(direction['Anim'], 'AnimTypeList')}
            for rates in rows(i, 'ScaleRates'):
                types = {tree.names[n] for n, _ in level._array(rates['AnimTypes'], 'II')}
                for weapon in types.intersection(TYPES):
                    name = names[weapon]
                    _, category, mode, heading = name.split('_')
                    if category != CATEGORIES[TYPES.index(weapon)]:
                        raise ValueError(f'Unexpected weapon in {name}')
                    links.add(name)
                    group = 'Forward' if 'F' in heading else 'Backward' if 'B' in heading else 'Side'
                    if len(heading) == 2:
                        group += 'Cross'
                    speeds[TYPES.index(weapon), MODES.index(mode), DIRECTIONS.index(heading)] = rates[group]
    for i in nodes('SA2Anim_SequenceByFall'):
        links.update(r['AnimName'] for r in rows(i, 'Anims'))
    for i in nodes('SA2Anim_SequenceByAnimType'):
        if tree.properties(i)[0].get('NameExpression', '').startswith('W_'):
            links.update(r['AnimName'] for r in rows(i, 'AnimTypeList') if r['AnimType'] in TYPES)
    if links != set(sequences) or not (np.isfinite(speeds).all() and speeds.min() > 0):
        raise ValueError(f'Unmatched animation tree links for {gender}: {links ^ set(sequences)}')

    mask, = nodes('AnimNode_MultiBlendPerBone')
    layer, = rows(mask, 'MaskList')
    roots = [r['BoneName'] for r, _, _ in nested_array(tree, mask, layer['BranchList'])]
    aim, = nodes('SA2Anim_AimOffset')
    profiles = {r['ProfileName']: r for r in rows(aim, 'Profiles')}
    offsets = []
    for name in ('Rifle', 'Pistol', 'Knife', 'Grenade', 'SubMachineGun', 'SniperRifle'):
        profile = profiles[name]
        values = {}
        for bone, first, end in nested_array(tree, aim, profile['AimComponents']):
            axes = []
            for direction in ('CU', 'CD'):
                raw = bone[direction]
                pos = tree.data.index(raw, first, end)
                data, after = tree.tags(pos, pos+len(raw))
                if after != pos+len(raw):
                    raise ValueError(f'Unexpected aim data for {name}')
                axes.append((*unpack('<4f', data['Quaternion']), *data['Translation']))
            values[bone['BoneName']] = axes
        offsets.append(values)
    return speeds, roots, offsets


def write_motion(output, rig, settings):
    """Supply data needed to layer the ready pose and aim on animated bones."""
    speeds, roots, offsets = settings
    bones, helper, _, parts, _ = rig
    names = [n.decode() for n in bones['f0']]
    spine, = [names.index(n) for n in roots if n.endswith('Point001')]
    origin = next(iter(parts.values()))[-1]
    upper = np.zeros(len(bones), bool)
    aim = np.zeros((len(offsets), 2, len(bones), 7), '<f4')
    aim[..., 3] = 1
    with output.open('wb') as stream:
        stream.write(pack('<4sIII', b'MOT3', len(bones), spine, helper))
        stream.write(speeds.tobytes())
        for i, name in enumerate(names):
            parent = bones['f3'][i]
            upper[i] = name in roots or upper[parent]
            stream.write(pack('<II3f', parent, int(upper[i]), *origin[i]))
            for weapon, values in enumerate(offsets):
                if name in values:
                    aim[weapon, :, i] = values[name]
        if (not upper[helper] or not np.isfinite(aim).all() or
                not np.allclose(np.linalg.norm(aim[..., :4], axis=-1), 1, atol=.001)):
            raise ValueError('Invalid animation tree offsets or jump mask')
        stream.write(aim.tobytes())


def action_names(content, grenade=False, sniper=False, smg=False, radio=False):
    """Resolve each weapon's original attachment archetype and stance overrides."""
    source = content / secondary.ARCH
    props = models.Package(source / 'WeaponAttachmentProperties/WeaponAttachmentProperties.upk')
    actions = {}
    weapons = ('MP5',) if smg else ('TRG21',) if sniper else ('G400',) if grenade else (
        'M4A1', 'USP45', 'Gurkha', 'AK47', 'Magnum')
    stages = ('EACTION_SELECT', 'EACTION_IDLE', 'EACTION_PINOUT_TAKE',
              'EACTION_PINOUT_TAKEN', 'EACTION_FIRING')
    if sniper or smg:
        stages = ('EACTION_SELECT', 'EACTION_RELOADING', 'EACTION_IDLE', 'EACTION_FIRING')
    if radio:
        weapons = ('M4A1', 'USP45', 'Gurkha', 'G400', 'MP5', 'TRG21')
        stages = tuple('EACTION_RADIOCHAT_' + signal for signal in ('GO', 'BACKUP', 'NO', 'OK', 'HOLD'))
    for slot, weapon in enumerate(weapons):
        pkg = models.Package(source / 'Weapons' / f'SA2Weapon_{weapon}.upk')
        attachment, = [e.name for e in pkg.imports.values() if e.name.startswith('WAProp_')]
        index, = [i for i, e in props.exports.items() if e.name == attachment]
        for entry, in level._array(props.properties(index)[0]['AnimationInfos'], 'i'):
            parent = props.exports[entry].archetype
            values = props.properties(entry)[0]
            mode = values.get('Mode') or props.properties(parent)[0]['Mode']
            if mode not in (stages if grenade or sniper or smg or radio else ('EACTION_SELECT', 'EACTION_RELOADING')):
                continue
            if weapon in ('AK47', 'Magnum') and mode != 'EACTION_RELOADING':
                continue
            node = entry if 'StateInfos' in values else parent
            for row in loadout_audio.tagged(props, node, 'StateInfos', array=True):
                info = secondary.substruct(props, node, row['Info'])
                crouch = ('EAStateStand', 'EAStateCrouched').index(row['State'].removesuffix('Zoomed'))
                key = (6 if mode == 'EACTION_RELOADING' else 0) + slot*2 + crouch
                if weapon in ('AK47', 'Magnum'):
                    # Preserve the original ten entries for older movement banks.
                    key = (10 if weapon == 'AK47' else 12) + crouch
                if radio:
                    key = 10*slot + 2*stages.index(mode) + crouch
                if grenade or smg:
                    key = stages.index(mode)*2 + crouch
                if sniper:
                    key = (0, 2, 4, 8)[stages.index(mode)] + crouch + 2*row['State'].endswith('Zoomed')
                looping = mode in ('EACTION_IDLE', 'EACTION_PINOUT_TAKEN') or (smg and mode == 'EACTION_FIRING')
                if key in actions or info['bLooping'] != looping or info['Rate'] <= 0:
                    raise ValueError(f'Unexpected {attachment} action {mode}')
                actions[key] = info['AnimName'], info['BlendTime'], info['Rate']
    if set(actions) != set(range(60 if radio else 8 if smg else 12 if sniper else 10 if grenade else 14)):
        raise ValueError('Missing attachment action')
    return actions


def action_deltas(pkg, index, bones, inverse, reference=None):
    """Express the authored local additive rotation and shift in the parent bind axes."""
    values = pkg.properties(index)[0]
    (base,), = level._array(values['AdditiveBasePoseAnimSeq'], 'i')
    (target,), = level._array(values['AdditiveTargetPoseAnimSeq'], 'i')
    dr, dt = secondary.local_tracks(pkg, index, bones)
    br, bt = secondary.local_tracks(pkg, base, bones)
    tr, tt = secondary.local_tracks(pkg, target, bones)
    # Female ADD_RC_Go_AR has a 0.002716 mesh-unit discrepancy on the two
    # foot IK helpers. Preserve the additive keys used by the game.
    tolerance = np.full((len(bones), 1), 1e-5)
    if values['SequenceName'] == 'ADD_RC_Go_AR' and len(bones) == 117:
        tolerance[np.isin(bones['f0'], [b'Bip_IK_Foot_R', b'Bip_IK_Foot_L'])] = .00272
    if (not values['bIsAdditive'] or not np.allclose(dr @ br[0], tr, rtol=0, atol=2e-6)
            or not np.allclose(dt + bt[0], tt, rtol=0, atol=tolerance)):
        raise ValueError(f'Invalid additive target for {values["SequenceName"]}')
    if reference is not None:
        # The locomotion bank starts from the category ready pose. Include its
        # correction so the additive target is exact when stationary.
        rr, rt = secondary.local_tracks(pkg, reference, bones)
        dr, dt = tr @ rr[0].transpose(0, 2, 1), tt - rt[0]
    # Use the largest diagonal for near-half-turns, where the skew part
    # alone loses precision. Keep the quaternion on the shortest arc.
    w = .5 * np.sqrt(np.maximum(0, 1 + np.trace(dr, axis1=2, axis2=3)))
    skew = dr - dr.transpose(0, 1, 3, 2)
    axis = skew[..., [2, 0, 1], [1, 2, 0]] / (4 * np.maximum(w[..., None], .01))
    for frame, joint in zip(*np.where(w < .01)):
        r = dr[frame, joint]
        i = np.argmax(r.diagonal())
        j, k = (i+1) % 3, (i+2) % 3
        v = axis[frame, joint]
        v[i] = .5 * np.sqrt(1 + r[i, i] - r[j, j] - r[k, k])
        v[j] = (r[i, j] + r[j, i]) / (4 * v[i])
        v[k] = (r[i, k] + r[k, i]) / (4 * v[i])
        scalar = (r[k, j] - r[j, k]) / (4 * v[i])
        w[frame, joint] = abs(scalar)
        if scalar < 0:
            v *= -1
    if not np.allclose(np.sum(axis**2, axis=-1) + w*w, 1, atol=.001):
        raise ValueError('Invalid action rotation')
    # Each skin matrix is animated_rotation @ inverse. Pre-multiplying
    # vectors by inverse.T cancels that bind correction during playback.
    basis = inverse[bones['f3']].transpose(0, 2, 1)
    basis[0] = np.eye(3)
    rows = np.empty((*w.shape, 7), '<f4')
    rows[..., :3] = (basis @ axis[..., None])[..., 0]
    rows[..., 3] = w
    rows[..., 4:] = (basis @ dt[..., None])[..., 0]
    if not np.isfinite(rows).all():
        raise ValueError('Invalid action data')
    return rows


def write_actions(output, pkg, rig, actions):
    bones, _, _, parts, _ = rig
    inverse = next(iter(parts.values()))[2]
    wanted = {name for name, _, _ in actions.values()}
    category = {'.sniper': 'SR', '.smg': 'SMG'}.get(output.suffix)
    if category:
        wanted.update((f'W_Ready_{category}', f'W_Sit_Ready_{category}'))
    clips = {}
    for i, entry in pkg.exports.items():
        if entry.kind != 'AnimSequence' or '.AnimSets.' not in pkg.path(entry.outer):
            continue
        name = pkg.properties(i)[0]['SequenceName']
        if output.suffix == ".radio" and pkg.path(entry.outer).split(".")[-1] != "Anim_PC_TP_" + name.split("_")[-1]:
            continue
        if name in wanted:
            if name in clips:
                raise ValueError(f'Ambiguous clip {name}')
            clips[name] = i
    with output.open('wb') as stream:
        stream.write(pack('<4sII', b'ACT1', len(bones), len(actions)))
        for slot, (name, blend, rate) in sorted(actions.items()):
            index = clips[name]
            base = clips[('W_Sit_Ready_' if slot % 2 else 'W_Ready_') + category] if category else None
            rows = action_deltas(pkg, index, bones, inverse, base)
            seconds = pkg.properties(index)[0]['SequenceLength']
            stream.write(pack('<IIff', slot, len(rows), seconds/rate, blend))
            stream.write(rows.tobytes())


def contacts(content, target):
    rows = []
    for female, gender in enumerate(('Male', 'Female')):
        pkg = secondary.third_person(content, gender)
        for name, index in sequences(pkg):
            parts = name.split('_')
            if len(parts) != 4 or parts[2] not in MODES:
                continue
            _, weapon, mode, heading = parts
            props = pkg.properties(index)[0]
            if 'Notifies' not in props:
                continue
            for event in loadout_audio.tagged(pkg, index, 'Notifies', array=True):
                node = event['Notify']
                if pkg.exports[node].kind != 'AnimNotify_Footstep':
                    continue
                phase = event.get('Time', 0) / props['SequenceLength']
                foot = pkg.properties(node)[0].get('FootDown', 0)
                if not 0 < phase < 1 or foot not in (0, 1):
                    raise ValueError(f'Invalid footstep in {name}')
                rows.append(f'{female} {CATEGORIES.index(weapon)} {MODES.index(mode)} '
                            f'{DIRECTIONS.index(heading)} {phase:.9g} {foot}\n')
    if len(rows) != 200:
        raise ValueError('Incomplete SA2 footstep events')
    (target / 'contacts.txt').write_text(''.join(rows))


def build(archive_path, content, target, families=None):
    target.mkdir(parents=True, exist_ok=True)
    contacts(content, target)
    tree = models.Package(content / TREE)
    actions = action_names(content)
    sniper = action_names(content, sniper=True)
    smg = action_names(content, smg=True)
    grenade = action_names(content, grenade=True)
    radio = action_names(content, radio=True)
    with models.source(archive_path) as archive, TemporaryDirectory(dir=target) as temp:
        for gender in ('Male', 'Female'):
            selected = [k for k in dict.fromkeys(families or sidearms.FAMILIES)
                        if k.startswith(gender[0].lower())]
            if not selected:
                continue
            pkg = secondary.third_person(content, gender)
            names = dict(sequences(pkg))
            settings = animation_tree(tree, gender, names)
            if len(names) != 176 or max(map(len, names)) > 16:
                raise ValueError('Invalid movement clip inventory')
            for key in selected:
                rig = sidearms.body_model(archive, content, key, gender, pkg)
                bones = rig[0]
                clips = {name: models.raw_tracks(pkg, index, name, bones)
                         for name, index in names.items()}
                output = Path(temp) / sidearms.family_path(key, 'soldier').with_suffix('.pose')
                preview_poses.write(output, rig, (list(bones['f0']), clips), None)
                write_motion(output.with_suffix('.motion'), rig, settings)
                write_actions(output.with_suffix('.actions'), pkg, rig, actions)
                write_actions(output.with_suffix(".grenade"), pkg, rig, grenade)
                write_actions(output.with_suffix(".sniper"), pkg, rig, sniper)
                write_actions(output.with_suffix(".smg"), pkg, rig, smg)
                write_actions(output.with_suffix(".radio"), pkg, rig, radio)
                print(key, len(clips), 'movement and stance clips,', len(actions)+len(grenade)+len(sniper)+len(smg)+len(radio), 'actions', flush=True)
        for file in Path(temp).rglob('*'):
            if file.is_file():
                destination = target / file.relative_to(temp)
                destination.parent.mkdir(parents=True, exist_ok=True)
                file.replace(destination)


if __name__ == '__main__':
    nested = models.ROOT / 'work/second' / models.ASSETS
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', type=Path, default=nested if nested.is_file()
                        else models.ROOT / 'Sudden Attack 2.zip')
    parser.add_argument('--content', type=Path, default=models.SOURCE, help='Path to SA-RE')
    parser.add_argument('--out', type=Path, default=models.ROOT / 'build/assets/movement')
    parser.add_argument('--family', choices=sidearms.FAMILIES, action='append')
    args = parser.parse_args()
    build(args.archive, args.content, args.out, args.family)
