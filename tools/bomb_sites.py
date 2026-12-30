"""Export the nonblocking SA2BombSiteVolume brushes from multiplayer levels."""
from itertools import product
from pathlib import Path

if __package__:
    from . import level
else:
    import level


def sites(path):
    package = level.Package(path)
    for index, entry in package.exports.items():
        if entry.kind != 'SA2BombSiteVolume':
            continue
        props = package.properties(index)[0]
        site = props.get('Site', 0)
        placement = level._placement(entry, props)
        hulls = level.hulls(package, props['BrushComponent'], 'BrushAggGeom')
        if site not in (0, 1) or not hulls:
            raise ValueError(f'Unsupported site {path} #{index}')
        for hull in hulls:
            points = [level.transform(placement, v) for v in hull]
            bounds = level._bounds(points)
            # Verify all eight corners before reducing the hull to a box.
            axes = list(zip(bounds[:3], bounds[3:]))
            if any(hi <= lo for lo, hi in axes) or len(points) != 8 or not all(
                any(max(abs(a-b) for a, b in zip(v, corner)) < .01 for v in points)
                for corner in product(*axes)
            ):
                raise ValueError(f'Nonrectangular site {path} #{index}')
            yield site, bounds


def export(root, out):
    out.mkdir(parents=True, exist_ok=True)
    for path in sorted(root.glob('*/*_LD.umap')):
        rows = list(sites(path))
        dest = out / (path.parent.name + '.txt')
        dest.write_text(''.join(f'{site} ' + ' '.join(format(x, '.9g') for x in bounds) + '\n'
                                for site, bounds in rows))
        if rows:
            print(path.stem, len(rows), 'site brushes')


if __name__ == '__main__':
    export(level.DEFAULT_MAP.parent, Path('build/objectives'))
