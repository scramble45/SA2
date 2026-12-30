"""Compare all supplied playable and preview levels to the data-only release."""
from collections import Counter
from pathlib import Path
from zipfile import ZipFile
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root))
from tools.level import Package
from tools.gamefiles import ASSETS, SCENES, inventory

content = root / 'work/SuddenAttack2/SA2Game/Content/SA-RE'
bundle = root / 'SA_Gamefiles.7z'
output = subprocess.check_output(['7z', 'l', '-slt', '-ba', str(bundle)], text=True)
names = [s[7:].replace('\\', '/') for s in output.splitlines() if s.startswith('Path = ')]
assert sorted(names) == inventory(root)
assert all(Path(s).suffix in ('.bin', '.frames', '.rgba', '.rgb', '.rig', '.pose', '.dyn', '.surfaces', '.txt', '.wav')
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
print(f'{len(paths)} runtime files, {len(matches)} two-team maps, {len(previews)} preview levels')
