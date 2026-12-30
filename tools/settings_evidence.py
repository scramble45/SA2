#!/usr/bin/env python3
"""Inspect SA2's static menu and rendering data without running the game or GFx movie."""
import argparse
from collections import defaultdict
import json
import math
from pathlib import Path
import re
import struct

if __package__:
    from .level import Package, hulls, _placement, transform
    from .scripts import DEFAULT_PACKAGE, iter_texts
    from .ui import gfx_tags
else:
    from level import Package, hulls, _placement, transform
    from scripts import DEFAULT_PACKAGE, iter_texts
    from ui import gfx_tags


def props(p, name):
    i, = [i for i, e in p.exports.items() if e.name == name]
    return i, p.properties(i)[0]


def tags(p, i, buf, array=False):
    """Read a tagged struct or array nested inside a package export."""
    e = p.exports[i]
    start = p.data.index(buf, e.offset, e.offset + e.size)
    end = start+len(buf)
    count = 1
    if array:
        count, = struct.unpack_from('<I', p.data, start)
        start += 4
    rows = []
    for _ in range(count):
        row, start = p.tags(start, end)
        rows.append(row)
    if start != end:
        raise ValueError(f'Trailing struct data in {p.stem} export {i}')
    return rows if array else rows[0]


class ABC:
    """Read only the Adobe ABC constant pool used in SA2_Options_Graphic."""
    def __init__(self, data):
        self.data = data
        self.pos = data.index(b'\x00', 4)+5  # DoABC flags, name and major/minor version
        for _ in range(2):
            for _ in range(1, self.uint()):
                self.uint()
        # Doubles follow the two variable-width integer pools.
        doubles = max(0, self.uint()-1)
        self.pos += 8*doubles
        self.strings = ['']+[self.string() for _ in range(1, self.uint())]
        for _ in range(1, self.uint()):  # namespaces
            self.uint()
            self.uint()
        for _ in range(1, self.uint()):  # namespace sets
            for _ in range(self.uint()):
                self.uint()
        self.names = ['']
        for _ in range(1, self.uint()):
            kind = self.uint()
            if kind in (7, 13):  # QName
                self.uint()
                name = self.strings[self.uint()]
            elif kind in (9, 14):  # Multiname
                name = self.strings[self.uint()]
                self.uint()
            elif kind in (27, 28):  # MultinameL
                self.uint()
                name = ''
            else:
                raise ValueError(f'Unsupported ABC name kind {kind}')
            self.names.append(name)

    def uint(self):
        result = 0
        for i in range(5):
            b = self.data[self.pos]
            self.pos += 1
            result |= (b & 127) << (7*i)
            if b < 128:
                return result
        raise ValueError('Bad ABC integer')

    def string(self):
        size = self.uint()
        self.pos += size
        return self.data[self.pos-size:self.pos].decode('utf8')

    def graphics_controls(self):
        # The authoring tool generated literal assignments in __setProp methods.
        # Match getlocal0/getproperty, pushbyte/pushstring/true/false, setproperty.
        controls = defaultdict(dict)
        for m in re.finditer(rb'\xd0\x66([\x01-\x7f])([\x24\x2c\x26\x27])', self.data[self.pos:]):
            name = self.names[m[1][0]]
            if not name.startswith(('normal', 'special')):
                continue
            buf = m.string
            pos = m.end()
            op = m[2][0]
            if op == 0x24:
                value = buf[pos]
                pos += 1
            elif op == 0x2c:
                index, pos = operand(buf, pos)
                value = self.strings[index]
            else:
                value = op == 0x26
            if buf[pos] == 0x61:
                prop, _ = operand(buf, pos+1)
                key = self.names[prop]
                if key in ('label', 'tooltipText', 'maximum', 'minimum', 'snapInterval', 'liveDragging'):
                    if value != '':
                        controls[name][key] = value
        if sum('label' in item for item in controls.values()) != 33:
            raise ValueError('Unexpected graphics panel')
        return dict(sorted(controls.items()))


def operand(buf, pos):
    # The UI movie references fewer than 16,384 constants.
    i = buf[pos]
    if i < 128:
        return i, pos+1
    if buf[pos+1] >= 128:
        raise ValueError('Unexpected operand width')
    return (i & 127) + (buf[pos+1] << 7), pos+2


def graphics(game):
    p = Package(game/'Script/SA2Game.u')
    q = Package(game/'Content/SA-RE/UI/SA2OptionCBT.upk')
    abc, = [data for kind, data in gfx_tags(q, 'SA2_Options_Graphic') if kind == 82]
    i, d = props(p, 'Default__SA2OptionDataGraphic')
    script, = [text for _, _, text in iter_texts(p, ['SA2OptionDataGraphic'])]
    update = script.split('function UpdateQuality()', 1)[1].split('function SendQuality', 1)[0]
    presets = {}
    for level, body in re.findall(r'case (\d+):(.+?)break;', update, re.S):
        presets[level] = {k: int(v) for k, v in re.findall(r'(\w+)\s*=\s*(\d+);', body)}
    if len(presets) != 4 or any(len(row) != 7 for row in presets.values()):
        raise ValueError('Unexpected graphics presets')
    overrides = {}
    for mode in ('Prologue', 'Survival', 'WaveDefense'):
        j, options = props(p, 'Default__SA2OptionData'+mode+'Graphic')
        overrides[mode] = tags(p, j, options['SystemSettingCommands'], True)
    return dict(controls=ABC(abc).graphics_controls(), presets=presets,
                resolutions=tags(p, i, d['Resolutions'], True),
                commands=tags(p, i, d['SystemSettingCommands'], True), overrides=overrides)


def physics(game):
    """Inventory the original player rigs, death clip lengths and weapon tuning."""
    content = game/'Content/SA-RE'
    report = {}
    for sex in ('Male', 'Female'):
        path, = content.rglob(f'PC_TP_{sex}_PhysicsAsset.upk')
        p = Package(path)
        bodies, joints, clips = [], [], {}
        for i, obj in p.exports.items():
            if obj.kind == 'RB_BodySetup':
                d = p.properties(i)[0]
                geom = tags(p, i, d['AggGeom'])
                shapes = {key: tags(p, i, values, True) for key, values in geom.items()}
                bodies.append(dict(export=i, bone=d['BoneName'], shapes=shapes,
                                   material=p.path(d.get('PhysMaterial', 0))))
            if obj.kind == 'RB_ConstraintSetup':
                d = p.properties(i)[0]
                joints.append(dict(export=i, **{k: v for k, v in d.items() if not isinstance(v, bytes)}))
            if obj.kind == 'PhysicalMaterial':
                d = p.properties(i)[0]
                report[p.path(i)] = {k: v for k, v in d.items() if not isinstance(v, bytes)}
        path, = content.rglob(f'Anim_PC_Third_{sex}.upk')
        p = Package(path)
        for i, e in p.exports.items():
            if e.kind != 'AnimSequence':
                continue
            d = p.properties(i)[0]
            if d.get('SequenceName', '').startswith('D_'):
                clips[d['SequenceName']] = dict(export=i, frames=d['NumFrames'], seconds=d['SequenceLength'])
        report[sex] = dict(bodies=bodies, constraints=joints, deathClips=clips)
    script = Package(game/'Script/SA2Game.u')
    report['corpseLifeSpan'] = props(script, 'Default__SA2Pawn')[1]['CorpseLifeSpan']
    d = props(script, 'Default__SA2Weapon')[1]
    report['weaponDefaults'] = {k: v for k, v in d.items() if k.startswith(('KDamage', 'KDeath'))}
    path, = content.rglob('SA2Weapon_M4A1.upk')
    d = Package(path).properties(127)[0]
    report['M4A1Overrides'] = {k: v for k, v in d.items() if k.startswith(('KDamage', 'KDeath'))}
    return report


def rgb(color):
    return tuple(c/255 for c in color[:3][::-1])


def fog(p, defaults):
    for index, e in p.exports.items():
        if e.kind not in defaults:
            continue
        d = defaults[e.kind] | p.properties(index)[0]
        if not d['bEnabled']:
            continue
        start = d.get('StartDistance', 0)
        if e.kind == 'HeightFogComponent':
            return (1, start, d['Density'], d.get('Height', 0), 0, 1, *rgb(d['LightColor']))
        color = rgb(d['OppositeLightColor'])
        # The fixed-function renderer has one fog color. On night maps use
        # the blue inscattering light rather than the warm opposing horizon.
        if p.stem.startswith(('Final_Salvatore_', 'Final_First_5min_')):
            color = rgb(d['LightInscatteringColor'])
        return (2, start, d['FogDensity'], d.get('FogHeight', 0), d['FogHeightFalloff'],
                d['FogMaxOpacity'], *color)
    return (0,)*9


def sun(p):
    for i, e in p.exports.items():
        if e.kind == 'DominantDirectionalLight':
            d = p.properties(i)[0]
            pitch, yaw, _ = (a*math.tau/65536 for a in d.get('Rotation', (-16384, 0, 0)))
            return (-math.cos(pitch)*math.cos(yaw), -math.cos(pitch)*math.sin(yaw), -math.sin(pitch))
    return (0, 0, 0)


def postprocess(p, i, data):
    d = tags(p, i, data)
    if 'FarImageProcessingFractions' in d:
        d.update(tags(p, i, d['FarImageProcessingFractions']))
    return {k: v for k, v in d.items() if not isinstance(v, bytes)}


def main_volume(p):
    """Prefer the broad background volume over interior volumes."""
    candidates = []
    for i, e in p.exports.items():
        if e.kind != 'PostProcessVolume':
            continue
        d = p.properties(i)[0]
        if not d.get('bEnabled', True):
            continue
        m = _placement(e, d)
        points = [transform(m, v) for hull in hulls(p, d['BrushComponent'], 'BrushAggGeom') for v in hull]
        size = math.prod(max(q)-min(q) for q in zip(*points))
        candidates.append((-size, d.get('Priority', 0), i))
    return min(candidates)[2]


def environment(game):
    engine = Package(game/'Script/Engine.u')
    defaults = {k: props(engine, 'Default__'+k)[1]
                for k in ('HeightFogComponent', 'ExponentialHeightFogComponent')}
    i, data = props(engine, 'Default__PostProcessVolume')
    settings = postprocess(engine, i, data['Settings'])
    for directory in sorted((game/'Content/SA-RE/Umap').iterdir()):
        if not directory.is_dir():
            continue
        path, = directory.glob('*_Art.umap' if directory.name == 'Lobby' else '*_ArtEnv.umap')
        p = Package(path)
        i = main_volume(p)
        override = postprocess(p, i, p.properties(i)[0]['Settings'])
        level, = directory.glob('*_P.umap')
        world = Package(level)
        j, = [j for j, e in world.exports.items() if e.kind == 'WorldInfo']
        baseline = settings | postprocess(world, j, world.properties(j)[0]['DefaultPostProcessSettings'])
        d = settings | override
        for k in d:
            flag = 'bOverride_'+(k[1:] if k.startswith('bEnable') else k)
            if d.get(flag) is False:
                d[k] = baseline.get(k, d[k])
        fields = (*fog(p, defaults), d['Bloom_Scale'] if d['bEnableBloom'] else 0,
                  d['Bloom_Threshold'], *rgb(d['Bloom_Tint']), d['DOF_FocusDistance'],
                  d['DOF_FocusInnerRadius'], d['DOF_MaxFarBlurAmount'] if d['bEnableDOF'] else 0,
                  d['Scene_TonemapperScale'], d['Contrast'], d['Sharpen'], *sun(p))
        yield directory.name, i, fields


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game', type=Path, default=DEFAULT_PACKAGE.parents[1])
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--environment', type=Path, help='write main map lighting and fog table')
    group.add_argument('--physics', action='store_true', help='print body and death timing data as JSON')
    args = parser.parse_args()
    if args.environment:
        lines = []
        for name, volume, values in environment(args.game):
            print(name, 'main volume', volume)
            lines.append(name+' '+' '.join(f'{v:.8g}' for v in values)+'\n')
        args.environment.parent.mkdir(exist_ok=True, parents=True)
        args.environment.write_text(''.join(lines))
    else:
        report = physics(args.game) if args.physics else graphics(args.game)
        print(json.dumps(report, ensure_ascii=False, indent=2))


if __name__ == '__main__':
    main()
