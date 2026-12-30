"""Extract preview camera poses from original non-PvP UE3 map packages."""
import argparse
from math import tau
from pathlib import Path
from struct import unpack_from

import level

CONTENT = level.DEFAULT_MAP.parents[2]
DESTINATION = Path(__file__).resolve().parents[1] / 'build/assets/maps'


def structs(package, owner, payload):
    """Read one array of tagged Kismet structs from the owning export."""
    obj = package.exports[owner]
    pos = package.data.index(payload, obj.offset, obj.offset + obj.size)
    end = pos + len(payload)
    count, = unpack_from('<I', payload)
    pos += 4
    for _ in range(count):
        fields, pos = package.tags(pos, end)
        yield fields
    if pos != end:
        raise ValueError(f'Unexpected sequence array in {package.path(owner)}')


def main_camera(package):
    """Follow the main lobby camera event, independent of export ordering."""
    event, = [i for i, o in package.exports.items() if o.kind == 'SA2LobbyEvent_Camera_Main']
    output, = structs(package, event, package.properties(event)[0]['OutputLinks'])
    link, = structs(package, event, output['Links'])
    action = link['LinkedOp']
    if package.exports[action].kind != 'SeqAct_SetCameraTarget':
        raise ValueError('Unexpected main camera action')
    variables = structs(package, action, package.properties(action)[0]['VariableLinks'])
    target, = [v for v in variables if v['LinkDesc'] == 'Cam Target']
    (variable,), = level._array(target['LinkedVariables'], 'i')
    camera = package.properties(variable)[0]['ObjValue']
    if package.exports[camera].kind != 'CameraActor':
        raise ValueError('Lobby event did not resolve to a camera')
    return camera


def player_eye(directory, location):
    """Find a flat support brush beneath the start and use the shared standing eye height."""
    x, y, z = location
    surfaces = []
    for volume in level.read_level(directory)['volumes']:
        for hull in volume['hulls']:
            pts = [level.transform(volume, v) for v in hull]
            a, b, _, d, e, top = level._bounds(pts)
            if not (a <= x <= d and b <= y <= e and abs(z-top-66) < 8):
                continue
            # Require a horizontal rectangular face covering the start.
            if all(any(abs(px-u) < .01 and abs(py-v) < .01 and abs(pz-top) < .01
                       for px, py, pz in pts) for u in (a, d) for v in (b, e)):
                surfaces.append((top, volume['actor']))
    if not surfaces:
        raise ValueError(f'No supporting floor at {location}')
    floor, brush = max(surfaces)
    return (x, y, floor+108), brush


def preview(directory, filename, start):
    package = level.Package(directory / filename)
    if start:
        index, = [i for i, obj in package.exports.items() if obj.name == start]
    else:
        index = main_camera(package)
    props = package.properties(index)[0]
    position = props['Location']
    source = f'{filename} #{index} {package.exports[index].name}'
    if start:
        position, support = player_eye(directory, position)
        source += f' on {support}'
    pitch, yaw, roll = props['Rotation']
    if roll:
        raise ValueError(f'Unexpected camera roll at {source}')
    return (*position, yaw*tau/65536, pitch*tau/65536), source


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=CONTENT)
    parser.add_argument('--out', type=Path, default=DESTINATION)
    args = parser.parse_args()
    root = args.content / 'SA-RE/Umap'
    for name, filename, start in (
        ('First_5min', 'Final_F5min_P.umap', 'PlayerStart_0'),
        ('WaveDefence', 'Final_WaveDefence_P.umap', 'SA2TeamPlayerStart_0'),
        ('Lobby', 'Final_Lobby_P.umap', None),
    ):
        pose, source = preview(root / name, filename, start)
        output = args.out / name / 'camera.txt'
        output.parent.mkdir(parents=True, exist_ok=True)
        row = ' '.join(f'{v:.9f}' for v in pose)
        output.write_text(row+'\n', encoding='ascii')
        print(f'{name} from {source}: {row}')


if __name__ == '__main__':
    main()
