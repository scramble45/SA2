# Sudden Attack 2 client archives

Use `SuddenAttack2.7z` for this build. It contains the same launcher and both game executables as the three-volume RAR inside `Sudden Attack 2.zip`. No files from the separate asset export are needed to reproduce the client directory. Preserve the original archives.

## Evidence

REA inspected the outer ZIP under evidence ID `ev_c98de83ee731064c5f514448b78aea7765bacf76fc73d88e32e46b949c8e8321`. The ZIP contains a folder with three RAR volumes and `SuddenAttack2Assets.zip`. The first volume is a self-extracting executable that 7-Zip can read directly as an archive.

| Supplied file | SHA-256 |
| --- | --- |
| `SuddenAttack2.7z` | `43ccb07e0a130e39e9f1f60d93be5862b1f1e2c7257f5bcd65145eb42a421b65` |
| `Sudden Attack 2.zip` | `6bfee4dd53756b30165ed1cbbf1f2729edc8f3e0083a6ede049e0be1b1a71ebf` |

The following observations come from local 7-Zip listings, Python ZIP metadata and the extracted files. REA's outer ZIP inventory alone cannot establish the nested contents.

* Both game archives list 1,134 regular files totaling 9,223,374,631 bytes. Every path and size matches. All 1,132 nonempty entries have matching recorded CRC-32 values. Two empty localization files have blank CRCs in the 7z listing and zero CRCs in the RAR listing.
* A direct byte comparison matched all five executables, including both crash reporters. The remaining files were compared by archive metadata. Matching CRCs do not establish byte identity.
* `SuddenAttack2.ver` reads `00052`. Both `SA2.exe.rev` files read `#100701`. The 828 paths in `SuddenAttack2.set` match the entire set of `.upk` packages. It is a package list. There are also 139 `.umap` maps and sublevels, one `.udk` and 17 `.u` script packages.
* Neither archive lists a standalone server executable or loose `.ini` files. The file inventory cannot establish whether server functionality or configuration is embedded in a shipped binary or package.
* The separate `SuddenAttack2Assets.zip` contains 3,545 files. These comprise 2,192 TGA, 647 PSK, 582 MAT, 119 PSKX, three ASCII and two PNG files. No additional game executables, scripts in UE3 package format or INI files appear in that inventory.

| Path under `SuddenAttack2/` | SHA-256 verified in both copies |
| --- | --- |
| `SuddenAttack2.exe` | `8046adc64cf35829f0245a82c1d7052f49fd9aaeaa79af33e41e7e1579b37f9a` |
| `Binaries/Win32/SA2.exe` | `98d22362baf3a59aaf644698707474b3e37d42502802df1bae767ac5f7038e6b` |
| `Binaries/Win64/SA2.exe` | `eb7f40ad035dfb9e3b17ce95409820af7b37913b1b96fb30d070e8352d4c0f43` |

## Reproduce the comparison

The following commands run from the project root on Linux with 7-Zip, Info-ZIP and Python 3.9 or newer. Allow about 9.3 GB for the normal extraction. The optional comparison also writes the 5.7 GB contents of the outer ZIP and a small executable sample. No self-extractor needs to run. The `-aos` and `-n` switches preserve existing files, so use fresh directories for an independent check.

```sh
7z x -aos -owork SuddenAttack2.7z
```

For the optional comparison, keep all three volumes together.

```sh
mkdir -p work/second
unzip -n -j 'Sudden Attack 2.zip' -d work/second
cd work/second
7z l -slt ../../SuddenAttack2.7z > 7zslt.txt
7z l -slt SuddenAttack2.part1.exe > rarslt.txt
7z x -aos -orarexe SuddenAttack2.part1.exe '*.exe' -r
find rarexe/SuddenAttack2 -name '*.exe' | sort | while IFS= read -r f
do
    cmp "$f" "../${f#rarexe/}" && echo "equal $f"
done
python3 - <<'PY'
from collections import Counter
from pathlib import Path
from zipfile import ZipFile

def index(file):
    rows = Path(file).read_text().partition('----------\n')[2].strip().split('\n\n')
    records = [dict(line.split(' = ', 1) for line in row.splitlines()
                    if ' = ' in line) for row in rows]
    files = {r['Path']: (int(r['Size']), r['CRC'] or '00000000')
             for r in records if r['Attributes'] == 'A'}
    assert len(files) == 1134
    return files

files = index('7zslt.txt')
assert files == index('rarslt.txt')
packages = {p.removeprefix('SuddenAttack2/') for p in files if p.endswith('.upk')}
manifest = Path('../SuddenAttack2/SuddenAttack2.set').read_text()
assert packages == set(manifest.replace('\\', '/').splitlines())
print(len(packages), sum(size for size, crc in files.values()))
print(Counter(Path(p).suffix for p in files))
with ZipFile('SuddenAttack2Assets.zip') as assets:
    print(Counter(Path(p.filename).suffix.lower() for p in assets.infolist()
                  if not p.is_dir()))
PY
```
