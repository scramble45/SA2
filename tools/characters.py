#!/usr/bin/env python3
"""Build the 16 extra SA2 player bodies and hands from supplied PSKs and UE3 animations."""

import argparse
from pathlib import Path
from struct import unpack_from
from tempfile import TemporaryDirectory

import numpy as np

if __package__:
    from . import models
    from .ui import texture
else:
    import models
    from ui import texture


# Original family frame names, corresponding to the portrait labels in SA2ChaImgKit.
PLAYERS = {
    'm_red02': 'Rider', 'm_blue02': 'Flash',
    'm_red03': 'Pierson', 'm_blue03': 'Stingray',
    'f_red01': 'Leona', 'f_blue01': 'Geni',
    'f_red02': 'Viper', 'f_blue02': 'Scarlet',
    'f_red03': 'Miya', 'f_blue03': 'Miya',
    'f_red04': 'Niki', 'f_blue04': 'Niki',
    'f_red05': 'Yasmin', 'f_blue05': 'Yasmin',
    'f_red06': 'Kimjiyoon', 'f_blue06': 'Kimjiyoon',
}
CLIPS = {'Male': (2036, 2057, 2037, 2002, 2194), 'Female': (1745, 1737, 1746, 1728, 1853)}
PC = Path('Character/CH_Original/PC_Original')
ANIMS = Path('Animation/Anim_Original/Anim_PC_Third_Person')


def weapon_socket(content, gender, character):
    folder = content / PC / 'PC_Third_Person' / ('PC_TP_' + gender)
    path = folder / (character + '.upk')
    if path.exists() or gender != 'Female' or not character.endswith(('04', '05')):
        return models.read_socket(path)
    # Female 04 and 05 are present in the PSK export only. Require agreement
    # across every female mesh package before using the shared rig attachment.
    for team in ('Red', 'Blue'):
        for number in ('01', '02', '03', '06'):
            src = folder / f'PC_TP_Female_{team}{number}.upk'
            name, transform = models.read_socket(src)
            if name != b'W_Helper' or not np.array_equal(transform, np.eye(3, 4)):
                raise ValueError(f'Inconsistent female weapon socket in {src}')
    return name, transform


def pierson_hands(content):
    # The exported PSK names these slots material_0 and material_1. Read the
    # actual material order after the 28-byte bounds of the supplied mesh.
    name = 'PC_FP_Male_Red03'
    pkg = models.Package(content / PC / 'PC_First_Person/PC_FP_Male' / (name + '.upk'))
    index, = [i for i, obj in pkg.exports.items() if obj.kind == 'SkeletalMesh' and obj.name == name]
    _, pos = pkg.properties(index)
    count, *slots = unpack_from('<Iii', pkg.data, pos + 28)
    if count != 2 or [pkg.exports[i].name for i in slots] != [name + '_Glove_Mat', name + '_Arm_Mat']:
        raise ValueError('Unexpected Pierson material slots')
    return {i: texture(pkg, pkg.exports[i].name.removesuffix('_Mat') + '_D') for i in slots}


def convert(archive, content, animation, key, out):
    gender = 'Male' if key.startswith('m_') else 'Female'
    team = key[2:-2].capitalize()
    person = gender + '_' + team + key[-2:]
    body = 'PC_TP_' + person
    base = f'- PC and NPC/Trd person (player characters)/{body}/{body}'
    paths = [base + '.psk', base + '_Hair.psk']
    if base + '_Bag.psk' in archive.NameToInfo:
        paths.append(base + '_Bag.psk')
    attachment = weapon_socket(content, gender, body)
    pieces = [models.RIFLE.format(p) for p in ('Upper', 'Barrel', 'Stock', 'Magazine')]
    models.emit_body(archive, paths, attachment, animation, pieces, '', out, CLIPS[gender])
    hands = 'PC_FP_' + person
    path = f'- PC and NPC/First person (arms)/{hands}/{hands}.psk'
    images = pierson_hands(content) if key == 'm_red03' else None
    weapon = content / models.ANIMATION.relative_to(models.SOURCE)
    return models.first_person(archive, weapon, team, '', out, path=path, images=images)


def build(path, content, out, selected=None):
    out.mkdir(parents=True, exist_ok=True)
    with models.source(path) as archive:
        gun_tracks = None
        for gender in ('Male', 'Female'):
            keys = [k for k in PLAYERS if k[0] == gender[0].lower() and (not selected or k in selected)]
            if not keys:
                continue
            animations = content / ANIMS / ('Anim_PC_TP_' + gender)
            package = models.Package(animations / f'Anim_PC_Third_{gender}.upk')
            for key in keys:
                print(key, PLAYERS[key], flush=True)
                with TemporaryDirectory(dir=out) as tmp:
                    tracks = convert(archive, content, package, key, Path(tmp))
                    if gun_tracks is not None and gun_tracks != tracks:
                        raise ValueError(f'Inconsistent weapon animation for {key}')
                    gun_tracks = tracks
                    target = out / key
                    target.mkdir(exist_ok=True)
                    # Publish the discovery marker only when all streams are ready.
                    for file in sorted(Path(tmp).iterdir(), key=lambda p: p.name == 'soldier-death.frames'):
                        file.replace(target / file.name)


if __name__ == '__main__':
    nested = models.ROOT / 'work/second' / models.ASSETS
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', type=Path, default=nested if nested.is_file()
                        else models.ROOT / 'Sudden Attack 2.zip')
    parser.add_argument('--content', type=Path, default=models.SOURCE, help='Path to SA-RE')
    parser.add_argument('--out', type=Path, default=models.ROOT / 'build/assets/characters')
    parser.add_argument('--family', choices=PLAYERS, action='append', help='Repeat to build a subset')
    args = parser.parse_args()
    build(args.archive, args.content, args.out, args.family)
