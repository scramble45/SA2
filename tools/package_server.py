#!/usr/bin/env python3
"""Create a self-contained Fly build context with the same assets as the local simulation."""
from pathlib import Path
import subprocess
import tarfile
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def package():
    assets = Path("build/assets")
    dirs = [assets, *(path.parent for path in sorted((ROOT / assets / "maps").glob("*/navigation.txt")))]
    if len(dirs) != 13:
        raise ValueError("Run make image-data before packaging the server")
    names = ["Dockerfile", "fly.toml", ".dockerignore", "docs/hosting.md", "build/server-static"]
    for code in ("3Supply", "ASupply", "Duo", "Mansion", "RadarSite", "Salvatore", "Waterfall"):
        names.append(f"build/objectives/{code}.txt")
    for level in dirs:
        for table in ("warehouse.txt", "navigation.txt", "cover.txt"):
            names.append((ROOT / level / table).relative_to(ROOT).as_posix())
    for family in ('Male', 'Female'):
        for suffix in ('nodes', 'pose', 'motion', 'actions', 'grenade', 'sniper', 'smg', 'radio'):
            names.append(f"build/assets/hit-nodes/{family}.{suffix}")
    out = ROOT / "dist" / "SA2-server-fly.tar.gz"
    out.parent.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        filtered = Path(tmp) / assets
        subprocess.run([ROOT / 'build/walk-links', ROOT / assets, filtered], check=True)
        archive(out, names, Path(tmp))
    print(f"{out}   {out.stat().st_size:,} bytes   {len(names)} files")


def archive(out, names, staging):
    with tarfile.open(out, "w:gz") as bundle:
        for name in names:
            source = ROOT / name
            if not source.is_file() or source.is_symlink():
                raise FileNotFoundError(name)
            if source.name == "navigation.txt":
                source = staging / name
            bundle.add(source, arcname=name, recursive=False)
    with tarfile.open(out) as bundle:
        if bundle.getnames() != names or not bundle.getmember("build/server-static").mode & 0o111:
            raise ValueError("Bad server bundle")


if __name__ == "__main__":
    package()
