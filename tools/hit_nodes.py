#!/usr/bin/env python3
"""Prepare private skeletal hit tables from SA2 damage settings and locomotion clips."""
import struct
import shutil

import numpy as np

if __package__:
    from . import ak47, locomotion, models, secondary, sidearms
else:
    import ak47, locomotion, models, secondary, sidearms


def settings(pkg, index):
    def tags(data):
        entry = pkg.exports[index]
        first = pkg.data.index(data, entry.offset, entry.offset + entry.size)
        return pkg.tags(first, first + len(data))[0]

    table = tags(pkg.properties(index)[0]['DamageWeightInfos'])
    for slot, _, _ in locomotion.nested_array(pkg, index, table['DamageWeightSlot']):
        row = tags(slot['Settings'])
        if row['BoneNickname'] != 'None':
            if row.get('bUsedBetweenBoneAndBone'):
                raise ValueError('Expected single bone hit nodes')
            yield row


def write_nodes(archive, assets, family, gender, anim, pkg, index):
    bones, _, _, parts, _ = sidearms.body_model(archive, models.SOURCE, family, gender, anim)
    names = [name.decode() for name in bones['f0']]
    _, _, inverse, origin = next(iter(parts.values()))
    source = assets / 'movement' / sidearms.family_path(family, 'soldier')
    if source.with_suffix('.bones').read_text().splitlines() != names + ['WeaponPoint']:
        raise ValueError('Hit skeleton does not match movement pack')
    nodes = list(settings(pkg, index))
    if len(nodes) != 23 or len({n['BoneNickname'] for n in nodes}) != 23:
        raise ValueError('Unexpected damage node set')
    with source.with_suffix('.nodes').open('w', encoding='ascii') as stream:
        for node in nodes:
            bone = names.index(node['BoneName'])
            # PoseBank stores a bind-to-mesh matrix. Convert the authored
            # local offset back to its bind-space point before sampling.
            point = origin[bone] + inverse[bone].T @ node['BoneOffset']
            if not np.isfinite(point).all():
                raise ValueError('Invalid hit node')
            print(node['BoneNickname'], bone, *point, node['Radius'], node['DamageFactor'],
                  node['Location'], node['Priority'], file=stream)


def build(archive, assets, client=False):
    out = assets / 'hit-nodes'
    out.mkdir(parents=True, exist_ok=True)
    pkg = models.Package(next(models.SOURCE.rglob('SA2DamageWeightTables.upk')))
    for gender, family, index in [('Male', 'm_blue01', 3), ('Female', 'f_blue01', 2)]:
        anim = secondary.third_person(models.SOURCE, gender)
        if client:
            for key in sidearms.FAMILIES:
                if key.startswith(family[0]) and key != family:
                    write_nodes(archive, assets, key, gender, anim, pkg, index)
        write_nodes(archive, assets, family, gender, anim, pkg, index)
        source = assets / 'movement' / sidearms.family_path(family, 'soldier')
        shutil.copyfile(source.with_suffix('.nodes'), out / (gender + '.nodes'))
        names = source.with_suffix('.bones').read_text().splitlines()[:-1]
        # Retain the animation matrices but omit all rendered vertices and weights.
        with source.with_suffix('.pose').open('rb') as src, (out / (gender + '.pose')).open('wb') as dst:
            magic, vertices, count, clips = struct.unpack('<4sIII', src.read(16))
            if magic != b'PSE1' or count != len(names) + 1 or clips != 176 or not 0 < vertices <= 300000:
                raise ValueError('Invalid movement pack')
            src.seek(vertices * 32, 1)
            dst.write(struct.pack('<4sIII', b'HIT1', 0, count, clips))
            shutil.copyfileobj(src, dst)
        for suffix in ('.motion', '.actions', '.grenade', '.sniper', '.smg', '.radio'):
            shutil.copyfile(source.with_suffix(suffix), out / (gender + suffix))
        print(gender, 23, 'hit nodes and', clips, 'movement clips')


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--client', action='store_true', help='also export every playable family')
    args = parser.parse_args()
    with ak47.source() as archive:
        build(archive, models.ROOT / 'build/assets', args.client)
