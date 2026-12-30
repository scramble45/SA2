#!/usr/bin/env python3
"""Extract the normal radar, calibration and loading image for the other SA2 PvP maps."""

import argparse
from pathlib import Path

if __package__:
    from .ui import Package, Sprites, save, texture
else:
    from ui import Package, Sprites, save, texture


# Directory, subimage from the matching frame of SA2HUD_Radar sprite 39,
# and the full image linked by the map's MapLoading movie.
MAPS = {
    '3Supply': (13, '3Supply_I2'),
    'ASupply': (15, 'ASupply_I2'),
    'CrossCounter': (17, 'Crosscounter_I1'),
    'MGarden': (19, 'MonkeyGarden_I2'),
    'NigerDelta': (21, 'Nigerdelta_I2'),
    'StormVill': (23, 'Stormvill_I2'),
    'Waterfall': (25, 'Waterfall_I2'),
    'CastleTown': (27, 'Castletown_I2'),
    'Duo': (29, 'Duo_I2'),
    'RadarSite': (31, 'RadarSite_I1'),
    'Salvatore': (33, 'Salvatore_I1'),
    'Mansion': (35, 'mansion_I2'),
}


def calibration(props):
    # SA2GFxHUD_Radar_Minimap.Update adds MinimapAngle to the negative
    # view rotation. Store its equivalent yaw bias in Unreal rotator units.
    x, y = props['ZeroPosition']
    scale = props['RadarMinimapScale']
    angle = props.get('MinimapAngle', 0)
    bias = round(16634 - angle * 65536 / 360)
    return f'{x:g} {y:g} {scale:g} {bias}\n'


def build(root, out):
    ui = root / 'SA-RE/UI'
    hud = Package(ui / 'SA2HUD.upk')
    movies = Package(ui / 'MapLoading.upk')
    radar = Sprites(hud, 'SA2HUD_Radar')
    props = {e.name.lower(): hud.properties(i)[0] for i, e in hud.exports.items()
             if e.kind == 'SA2GFxHUD_MinimapProperty'}
    for name, (subimage, background) in MAPS.items():
        info = props[name.lower()]
        if info['MapName'].lower() != name.lower():
            raise ValueError(f'Unexpected radar key for {name}')
        loading = texture(movies, background)
        if loading.size not in ((1920, 1080), (1920, 1084)):
            raise ValueError(f'Unexpected loading texture size for {name}')
        target = out / name
        target.mkdir(parents=True, exist_ok=True)
        save(target, 'minimap', radar[subimage])
        save(target, 'loading', loading.crop((0, 0, 1920, 1080)))
        (target / 'radar.txt').write_bytes(calibration(info).encode('ascii'))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=Path('work/SuddenAttack2/SA2Game/Content'))
    parser.add_argument('--output', type=Path, default=Path('build/assets/maps'))
    args = parser.parse_args()
    build(args.content, args.output)
