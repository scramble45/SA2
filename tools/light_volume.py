"""Export 870/109 light volumes and local sources for characters and weapons."""
from math import cos, radians, sin, tau
from pathlib import Path
from struct import Struct, unpack_from

import numpy as np

if __package__:
    from .blood import structs
    from .level import DEFAULT_MAP, Package
    from .lighting import _component
else:
    from blood import structs
    from level import DEFAULT_MAP, Package
    from lighting import _component

HEADER = Struct('<4sI3f')
LOCAL_HEADER = Struct('<4sI')
LOCAL_LIGHT = Struct('<13fI')
SAMPLE = np.dtype([('position', '<f4', 3), ('radius', '<f4'), ('angles', 'u1', 4),
                   ('colors', 'u1', (3, 4)), ('shadow', 'u1')])
ROOT = Path(__file__).resolve().parents[1]


def samples(level):
    """The count and enclosing box must both agree with the fixed 870/109 Level tail."""
    # The shipped maps end the Level with 73 zero bytes following the sample array.
    end = len(level) - 73
    if end < 37 or any(level[end:]):
        return None
    counts = np.arange(1, (end - 37) // SAMPLE.itemsize + 1)
    if not len(counts):
        return None
    # Work backwards from the tail instead of assuming a fixed number of actors.
    rows = np.ndarray(len(counts), '<u4', buffer=level, offset=end-4-SAMPLE.itemsize,
                      strides=(-SAMPLE.itemsize,))
    found = []
    for count in counts[rows == counts]:
        begin = end - count * SAMPLE.itemsize
        initialized, *bounds, valid, pad = unpack_from('<I6fBI', level, begin - 37)
        if (initialized, valid, pad) != (1, 1, 0):
            continue
        if not all(lo <= hi for lo, hi in zip(bounds[:3], bounds[3:])):
            raise ValueError('Inverted light volume')
        data = np.frombuffer(level, SAMPLE, count, begin)
        if not (np.all(np.isfinite(data['position'])) and
                np.all((data['radius'] > 0) & (data['radius'] < 100000)) and
                np.all(data['shadow'] <= 1) and np.max(data['colors'][:, :, 3]) < 160):
            raise ValueError('Invalid light sample')
        found.append(data)
    if len(found) > 1:
        raise ValueError('Ambiguous light volume')
    return found[0] if found else None


def actor_source(pkg, index):
    """Only ordinary static point and spot lights composited into the pawn environment."""
    actor = pkg.properties(index)[0]
    component = actor['LightComponent']
    props = pkg.properties(component)[0]
    channels = props.get('LightingChannels')
    # Engine.u #8427 enables CompositeDynamic. The static archetypes turn
    # off Dynamic, which the light environment replaces with CompositeDynamic.
    if (not props.get('bEnabled', True) or not props.get('bAllowCompositingIntoDLE', True)
            or (channels and not structs(pkg, component, channels).get('CompositeDynamic', True))):
        return None
    if props.get('Function') or 'Translation' in props or 'Rotation' in props:
        raise ValueError('Unsupported local light transform or function: ' + pkg.path(index))
    color = np.asarray(props.get('LightColor', (255, 255, 255))[:3][::-1]) / 255.
    color = color**2.2 * props.get('Brightness', 1)
    axis, inner, outer = (0, 0, 0), 1., -2.
    if pkg.exports[index].kind == 'SpotLight':
        pitch, yaw, _ = (v * tau / 65536 for v in actor.get('Rotation', (-16384, 0, 0)))
        axis = (cos(yaw)*cos(pitch), sin(yaw)*cos(pitch), sin(pitch))
        # Some cones have equal or reversed limits. Retain a hard edge.
        outer = cos(radians(props.get('OuterConeAngle', 44)))
        inner = max(outer, cos(radians(props.get('InnerConeAngle', 0))))
    shadow = props.get('CastShadows', True) and props.get('CastStaticShadows', True)
    return (*actor['Location'], *color, props.get('Radius', 1024), props.get('FalloffExponent', 2),
            *axis, inner, outer, int(shadow))


def extract(directory, sources=None):
    blocks = []
    sun = np.zeros(3)
    for path in sorted(directory.glob('*.umap')):
        # These object-only sublevels contain the same unrelated baked array in
        # three maps. Do not let it contaminate the level-specific ArtData.
        if path.stem.endswith('_Ob'):
            continue
        pkg = Package(path)
        for i, obj in pkg.exports.items():
            if obj.kind == 'Level':
                block = samples(pkg.data[obj.offset:obj.offset + obj.size])
                if block is not None:
                    blocks.append(block)
            elif obj.kind == 'DominantDirectionalLight' and path.stem.endswith('_ArtEnv'):
                props = _component(pkg, pkg.properties(i)[0]['LightComponent'])
                bgr = props.get('LightColor', (255, 255, 255))[:3]
                sun = (np.array(bgr[::-1]) / 255) ** 2.2 * props.get('Brightness', 1)
            elif sources is not None and obj.kind in ('PointLight', 'SpotLight'):
                source = actor_source(pkg, i)
                if source:
                    sources.append(source)
    if not blocks:
        raise ValueError('No baked lighting in ' + directory.name)
    return np.concatenate(blocks), sun


def build(root=DEFAULT_MAP.parent, out=ROOT/'build/assets'):
    for directory in sorted(p for p in root.iterdir() if p.is_dir()):
        target = out if directory.name == 'WareHouse' else out/'maps'/directory.name
        sources = []
        data, sun = extract(directory, sources)
        target.mkdir(parents=True, exist_ok=True)
        (target/'light-volume.bin').write_bytes(
            HEADER.pack(b'LV01', len(data), *sun) + data.tobytes())
        # Keep LV01 byte-compatible with clients that reject trailing data.
        with (target/'actor-lights.bin').open('wb') as out_file:
            out_file.write(LOCAL_HEADER.pack(b'AL01', len(sources)))
            for record in sources:
                out_file.write(LOCAL_LIGHT.pack(*record))
        print(directory.name, len(data), 'light samples,', len(sources), 'local sources')


if __name__ == '__main__':
    build()
