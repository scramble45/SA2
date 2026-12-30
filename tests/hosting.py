"""Verify the packaged Fly build context and exercise its actual static executable."""
from pathlib import Path
import os
import subprocess
import sys
import tarfile
import tempfile
import tomllib

root = Path(__file__).resolve().parents[1]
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
    assert sum(f.name == "cover.txt" for f in tables) == 13
    assert (build / 'server-static').read_bytes() == (root / 'build/server-static').read_bytes()
    subprocess.run([sys.executable, str(root / 'tests/network.py')], check=True,
                   env=dict(os.environ, SA2_TEST_DATA=str(build), SA2_TEST_SERVER='server-static'))
    subprocess.run([sys.executable, str(root / 'tests/bomb_network.py')], cwd=folder, check=True,
                   env=dict(os.environ, SA2_BOMB_SERVER=str(build / 'server-static')))
