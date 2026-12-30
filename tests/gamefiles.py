"""Compare all supplied playable and preview levels to the data-only release."""
import argparse
from collections import Counter
from pathlib import Path
from zipfile import ZipFile
import sys

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root))
from tools.level import Package
from tools.gamefiles import ASSETS, SCENES, archive_members, inventory

content = root / 'work/SuddenAttack2/SA2Game/Content/SA-RE'
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('bundle', nargs='?', type=Path)
parser.add_argument('--beside-exe', action='store_true')
args = parser.parse_args()
bundle = args.bundle or root / ('SA_Assets.7z' if args.beside_exe else 'SA_Gamefiles.7z')
prefix = ASSETS.parent if args.beside_exe else Path('.')
folders, files = archive_members(bundle)
names = [(prefix / path).as_posix() for path in files]
assert sorted(names) == inventory(root)
assert sorted(folders) == sorted({parent.as_posix() for name in names
                                  for parent in Path(name).relative_to(prefix).parents
                                  if parent != Path('.')})
assert ASSETS.relative_to(prefix).as_posix() in folders
assert 'build/assets/menu/lobby.rgba' in names
assert len({name.casefold() for name in names}) == len(names), 'Windows file name collision'
assert sum(s.endswith('soldier.phys') for s in names) == 18
assert all(Path(s).suffix in ('.bin', '.frames', '.rgba', '.rgb', '.rig', '.phys', '.pose', '.dyn', '.surfaces', '.txt', '.wav')
           and Path(s).is_relative_to(ASSETS) for s in names)
paths = set(names)
stages = sorted((content / 'Umap').glob('*/*_P.umap'))
assert len(stages) == 16
matches, previews = [], []
for source in stages:
    stage = source.parent.name
    p = Package(source)
    counts = Counter(p.properties(i)[0].get('TeamNumber', 0)
                     for i, e in p.exports.items() if e.kind == 'SA2TeamPlayerStart')
    folder = ASSETS if stage == 'WareHouse' else ASSETS / 'maps' / stage
    assert (folder / 'warehouse.bin').as_posix() in paths
    assert (folder / 'light.rgb').as_posix() in paths
    if set(counts) == {0, 1}:
        matches.append(stage)
        for item in ('minimap.rgba', 'loading.rgba', 'navigation.txt', 'warehouse.txt'):
            assert (folder / item).as_posix() in paths
        starts = Counter(int(line.split()[1]) for line in (root / folder / 'warehouse.txt').read_text().splitlines()
                         if line.startswith('spawn '))
        assert starts == counts, (stage, starts, counts)
    else:
        previews.append(stage)
        assert (folder / 'camera.txt').as_posix() in paths
    print(stage, dict(counts))
assert sorted(previews) == sorted(SCENES)
for filename in ('EnvyEntry.udk', 'LobbyDedi.umap'):
    data = Package(content / 'ProgramUmap' / filename)
    assert not any(e.kind == 'SA2TeamPlayerStart' for e in data.exports.values())
extra = root / 'work/second/SuddenAttack2Assets.zip'
if extra.is_file():
    with ZipFile(extra) as assets:
        assert not any(name.lower().endswith(('.umap', '.udk')) for name in assets.namelist())
print(f'{len(paths)} runtime files, {len(folders)} folders, {len(matches)} two-team maps, '
      f'{len(previews)} preview levels')
