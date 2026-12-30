"""Verify the packaged Fly build context and exercise its actual static executable."""
from pathlib import Path
import json
import os
import subprocess
import sys
import tarfile
import tempfile
import tomllib

root = Path(__file__).resolve().parents[1]

def check_link_filter(maps):
    # A wall blocks the direct path. Node 1 has no return path. Removing it
    # must renumber the detour and preserve links in both directions.
    with tempfile.TemporaryDirectory() as tmp:
        source, dest = Path(tmp) / "input", Path(tmp) / "output"
        for path in maps:
            folder = source / path
            folder.mkdir(parents=True, exist_ok=True)
            (folder / "warehouse.txt").write_text(
                "box -200 -200 -10 200 200 0\nbox 31 -2 0 33 2 150\n"
                "spawn 0 0 0 0 0\nspawn 1 64 0 0 0\n")
            (folder / "navigation.txt").write_text(
                "0 0 0 1 2 3\n0 -32 0\n64 0 0 0 4\n0 32 0 0 4\n64 32 0 2 3\n")
        subprocess.run([root / "build/walk-links", source, dest], stdout=subprocess.PIPE, check=True)
        for path in maps:
            assert (dest / path / "navigation.txt").read_text().splitlines() == [
                "0 0 0 2", "64 0 0 3", "0 32 0 0 3", "64 32 0 1 2"]


with tempfile.TemporaryDirectory() as tmp:
    with tarfile.open(root / 'dist/SA2-server-fly.tar.gz') as package:
        package.extractall(tmp, filter='data')
    folder = Path(tmp)
    config = tomllib.loads((folder / 'fly.toml').read_text())
    service, = config['services']
    assert service['protocol'] == 'tcp' and service['internal_port'] == 7450
    assert service['ports'] == [{'port': 7443, 'handlers': ['tls']}]
    assert service['tcp_checks'] and service['min_machines_running'] == 1
    docker = (folder / config['build']['dockerfile']).read_text()
    assert 'EXPOSE 7450' in docker and 'USER 65532:65532' in docker
    build = folder / 'build'
    tables = [f for f in (build / 'assets').rglob('*') if f.is_file()]
    assert (build / 'objectives/3Supply.txt').read_bytes() == (root / 'build/objectives/3Supply.txt').read_bytes()
    assert '"--bomb-sites", "objectives"' in docker
    nodes = {f.name for f in tables if f.parent == build / 'assets/hit-nodes'}
    assert nodes == {f'{family}.{suffix}' for family in ('Male', 'Female')
                     for suffix in ('nodes', 'pose', 'motion', 'actions', 'grenade', 'sniper', 'smg', 'radio')}
    maps = [f for f in tables if f.name in ('warehouse.txt', 'navigation.txt')]
    assert len(maps) == 26 and len(tables) == 55
    check_link_filter({f.parent.relative_to(build / "assets") for f in maps})
    assert sum(f.name == "cover.txt" for f in tables) == 13
    assert (build / 'server-static').read_bytes() == (root / 'build/server-static').read_bytes()
    # Use the packaged collision and filtered waypoints, including the separate Warehouse graph.
    subprocess.run([root / 'build/routes'], cwd=folder, check=True)
    audit = subprocess.check_output([root / 'build/map-routes'], cwd=folder, text=True)
    results = json.loads(audit)
    print(f"Packaged routes passed on {len(results)} additional arenas, "
          f"{sum(record['passed'] for record in results.values())} routes", flush=True)
    subprocess.run([sys.executable, str(root / 'tests/network.py')], check=True,
                   env=dict(os.environ, SA2_TEST_DATA=str(build), SA2_TEST_SERVER='server-static'))
    subprocess.run([sys.executable, str(root / 'tests/bomb_network.py')], cwd=folder, check=True,
                   env=dict(os.environ, SA2_BOMB_SERVER=str(build / 'server-static')))
