#!/usr/bin/env python3
"""Read the supplied game settings, control slots and tutorial input hints without running code."""
import argparse
import json
from pathlib import Path
import re

if __package__:
    from . import level, scripts
    from .loadout_audio import tagged
else:
    import level
    import scripts
    from loadout_audio import tagged


def controls(root):
    package = level.Package(root / 'Script/SA2Game.u')
    texts = {name: source for _, name, source in scripts.iter_texts(package)
             if name.startswith('SA2OptionData')}
    fields = re.findall(r'ControlProps\[index\]\.(Key\w+)\s*=\s*PlayerOptionControl\.(us_key\w+)',
                        texts['SA2OptionDataControl'])
    commands = {s['Variable']: s['Command'] for s in tagged(package, 24904, 'SystemSettingCommands', array=True)
                if s['Variable']}
    if set(commands) != dict(fields).keys() or len(fields) != 44:
        raise ValueError('Control mappings do not agree with the original script')

    # Search the embedded Scaleform controller's static identifier strings only.
    ui = level.Package(root / 'Content/SA-RE/UI/SA2OptionCBT.upk')
    movie = ui.properties(5)[0]['RawData']
    buttons = {'Key'+group+number for group, number in re.findall(
        r'__setProp_key(Moving|Combat|Community|Etc)_(\d+)', movie.decode('latin1'))}
    bindings = [dict(slot=k, field=v, command=commands[k], button=k in buttons) for k, v in fields]
    if buttons != {k for k in commands if commands[k]}:
        raise ValueError('Control buttons do not agree with the command list')

    # For this UE3 revision, the tagged defaults follow the 52-byte ScriptStruct header.
    defaults = {}
    for i in (6062, 24819):
        entry = package.exports[i]
        values, end = package.tags(entry.offset+52, entry.offset+entry.size)
        if end != entry.offset+entry.size:
            raise ValueError(f'Unexpected settings struct {entry.name}')
        defaults[entry.name] = dict(count=len(values), nonzero={k: v for k, v in values.items() if v})

    tutorial = level.Package(root / 'Content/SA-RE/Umap/First_5min/Final_F5min_AIPlan.umap')
    prompts = {i: tutorial.properties(i)[0]['ObjComment'] for i in range(4502, 4509)}
    events = {i: [tutorial.names[n] for n, _ in level._array(tutorial.properties(i)[0]['InputNames'], 'ii')]
              for i in (5692, 5693, 5694)}
    config = {key: re.findall(r'\bvar\s+(?:private\s+)?config\s+int\s+(\w+)', texts['SA2OptionData'+key])
              for key in ('Cam', 'Community', 'Control', 'GamePlay', 'Handling', 'Sound')}
    labels = [v['Text'] for v in tagged(package, 24981, 'ShowOurArmyTypes', array=True)]
    return dict(actions=bindings, struct_defaults=defaults, integer_options=config, teammate_labels=labels,
                tutorial_prompts=prompts, tutorial_input_events=events)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game', type=Path, default=scripts.DEFAULT_PACKAGE.parents[1])
    args = parser.parse_args()
    print(json.dumps(controls(args.game), ensure_ascii=False, indent=2))
