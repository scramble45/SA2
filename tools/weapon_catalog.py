#!/usr/bin/env python3
"""Read explicit multiplayer weapon overrides, keeping AI and human variants separate."""
import json
from struct import unpack_from

if __package__:
    from .loadout_audio import ROOT, level, tagged
else:
    from loadout_audio import ROOT, level, tagged


def catalog(root=ROOT / 'work/SuddenAttack2/SA2Game/Content/SA-RE/Archetypes/AT_Original/Weapons'):
    for path in sorted(root.glob('SA2Weapon_*.upk')):
        package = level.Package(path)
        for index, entry in package.exports.items():
            if not entry.kind.startswith('SA2Weap') or not entry.name.startswith('SA2Weap'):
                continue
            if any(part in entry.kind for part in ('Comp', 'Attachment', 'Proj', 'Stat', 'Part', 'Logics')):
                continue
            props, _ = package.properties(index)
            if 'FireAnimData' not in props or 'EquipAnimData' not in props:
                continue
            row = dict(package=path.stem, export=index, name=entry.name, weapon_class=entry.kind,
                       bot=entry.name.endswith('_AIBOT'))
            for key, fmt in [('MaxMagazineSize', 'i'), ('MaxAmmoCount', 'i'), ('WeaponRange', 'f')]:
                if key in props:
                    row[key] = unpack_from('<' + fmt, props[key], 4)[0]
            for key in ('InstantHitDamage', 'ProcessIntantFireTimes'):
                if key in props:
                    row[key] = [x for x, in level._array(props[key], 'f')]
            if 'FireModeTypes' in props:
                row['FireModeTypes'] = [package.names[n] for n, _ in level._array(props['FireModeTypes'], 'ii')]
            for key in ('FireAnimData', 'ReloadAnimData', 'EquipAnimData', 'PostFireAnimData'):
                if key not in props:
                    continue
                clips = (tagged(package, index, key, array=True) if key in ('FireAnimData', 'ReloadAnimData')
                         else [tagged(package, index, key)])
                row[key] = []
                for clip in clips:
                    action = {k: clip[k] for k in ('ArmAnimName', 'Duration') if k in clip}
                    if clip.get('Sound'):
                        action['Sound'] = package.path(clip['Sound'])
                    row[key].append(action)
            yield row


if __name__ == '__main__':
    print(json.dumps(list(catalog()), indent=2, allow_nan=False))
