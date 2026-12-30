#!/usr/bin/env python3
"""Start the local server and game, or join an existing SA2R4 server."""
import argparse
import asyncio
from contextlib import asynccontextmanager, AsyncExitStack
import os
from pathlib import Path
import re
import socket
import ssl
import sys

ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
WINDOWS = sys.platform == "win32"
LOOPBACK = "127.0.0.1"


def master(path):
    """Read the same simple settings as a direct launch of sa2-client."""
    cfg = {}
    if not path.exists():
        return cfg
    for number, line in enumerate(path.read_text(encoding='utf-8-sig').splitlines(), 1):
        line = line.strip()
        if not line or line.startswith('#'):
            continue
        key, sep, value = line.partition('=')
        key = key.strip()
        if not sep or key in cfg or key not in ('ip', 'port', 'tls_name', 'room', 'name'):
            raise ValueError(f'Invalid or repeated master.cfg setting on line {number}')
        cfg[key] = value.strip()
    for key, length in [('name', 16), ('room', 40)]:
        if key in cfg and not re.fullmatch(r'[a-zA-Z0-9_-]{1,%d}' % length, cfg[key]):
            raise ValueError(f'Invalid {key} in master.cfg')
    host, tls = cfg.get('ip', ''), cfg.get('tls_name', '')
    if (not all(re.fullmatch(r'[a-zA-Z0-9.:-]{0,253}', x) for x in (host, tls))
            or (tls and not host) or (host.lower().endswith('.fly.dev') and not tls)):
        raise ValueError('Check ip and tls_name in master.cfg. Fly requires tls_name.')
    port = cfg.get('port')
    if port and (not re.fullmatch(r'[0-9]{1,5}', port) or not 1 <= int(port) <= 65535):
        raise ValueError('Invalid port in master.cfg')
    return cfg


def arguments(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    dest = ap.add_mutually_exclusive_group()
    dest.add_argument("--connect", metavar="HOST", help="join a trusted LAN server")
    dest.add_argument("--fly", metavar="APP", help="join APP.fly.dev over TLS")
    dest.add_argument("--local", action="store_true", help="ignore master.cfg and start a private server")
    dest.add_argument("--lan", action="store_true", help="host on all IPv4 interfaces")
    ap.add_argument("--port", type=int, help="network port (LAN 7450, Fly 7443)")
    ap.add_argument("--proton", action="store_true", help="run the Windows client under Proton on Linux")
    ap.add_argument("--fill", type=int, default=2, help="fill to N total players with bots")
    ap.add_argument("--goal", type=int, default=100, help="kills to win on the local server")
    ap.add_argument("--room")
    ap.add_argument("--name")
    ap.add_argument("--map", default="warehouse")
    ap.add_argument("--character", help="family, e.g. m_red01 or f_blue02")
    ap.add_argument("--max-graphics", action="store_true", help="one launch at High quality, native resolution and uncapped FPS")
    ap.add_argument("--uncapped", action="store_true", help="remove the frame limit for this launch")
    ap.add_argument("--width", type=int)
    ap.add_argument("--height", type=int)
    ap.add_argument("--sensitivity", type=float)
    ap.add_argument("--quick", action="store_true", help="skip the lobby")
    ap.add_argument("--demo", action="store_true", help="walk, shoot and reload automatically")
    ap.add_argument("--seconds", type=float, help="stop after N seconds of gameplay")
    ap.add_argument("--capture", metavar="FILE.ppm")
    a = ap.parse_args(argv)
    # Never accidentally forward a configured private room code to another host.
    cfg = {} if a.local or a.connect or a.fly or a.lan else master(BUILD / "master.cfg")
    a.tls_name = cfg.get("tls_name")
    a.connect = a.connect or cfg.get("ip")
    if a.port is None and cfg.get("port"):
        a.port = int(cfg["port"])
    if a.room is None:
        a.room = os.getenv("SA2_ROOM", cfg.get("room", "local"))
    if a.name is None:
        a.name = cfg.get("name", "Player")
    if a.fly and not re.fullmatch(r'[a-z0-9](?:[a-z0-9-]{0,60}[a-z0-9])?', a.fly):
        ap.error("Use the Fly app name without .fly.dev")
    if a.port is not None and not 0 < a.port < 65536:
        ap.error("Invalid port")
    if a.proton and not sys.platform.startswith("linux"):
        ap.error("--proton is only for Linux")
    if (a.width is not None and not 800 <= a.width <= 8192) or (a.height is not None and not 500 <= a.height <= 8192):
        ap.error("Window dimensions must be between 800x500 and 8192x8192")
    if a.capture and not (a.seconds and a.seconds > 0):
        ap.error("--capture needs a positive --seconds")
    return a


@asynccontextmanager
async def tls_relay(host, port, context=None, server_name=None):
    """The local client talks to one loopback listener for its lifetime."""
    context = context or ssl.create_default_context()
    if not context.check_hostname or context.verify_mode != ssl.CERT_REQUIRED:
        raise ValueError("TLS certificate and hostname verification required")
    active = set()

    async def pump(reader, writer):
        while data := await reader.read(65536):
            writer.write(data)
            await writer.drain()

    async def bridge(local_reader, local):
        current = asyncio.current_task()
        active.add(current)
        remote = None
        streams = []
        try:
            remote_reader, remote = await asyncio.wait_for(
                asyncio.open_connection(host, port, ssl=context, server_hostname=server_name or host), 12)
            streams = [asyncio.create_task(pump(local_reader, remote)),
                       asyncio.create_task(pump(remote_reader, local))]
            done, _ = await asyncio.wait(streams, return_when=asyncio.FIRST_COMPLETED)
            for job in done:
                job.result()
        except (OSError, asyncio.TimeoutError) as exc:
            print(f"Connection to {host} failed. {exc}", file=sys.stderr)
        finally:
            for job in streams:
                job.cancel()
            local.close()
            if remote:
                remote.close()
            await asyncio.gather(*streams, return_exceptions=True)
            active.discard(current)

    async with await asyncio.start_server(bridge, LOOPBACK, 0) as server:
        try:
            yield server.sockets[0].getsockname()[1]
        finally:
            server.close()
            for job in active:
                job.cancel()
            await asyncio.gather(*active, return_exceptions=True)


async def stop(child):
    if child.returncode is None:
        try:
            child.terminate()
            await asyncio.wait_for(child.wait(), 5)
        except ProcessLookupError:
            pass
        except asyncio.TimeoutError:
            child.kill()
            await child.wait()


@asynccontextmanager
async def host_game(port, lan, fill, goal):
    if not port:
        if lan:
            port = 7450
        else:
            with socket.socket() as probe:
                probe.bind((LOOPBACK, 0))
                port = probe.getsockname()[1]
    exe = BUILD / ("sa2-server.exe" if WINDOWS else "sa2-server")
    if not exe.is_file():
        raise RuntimeError("This package contains the client only. Copy master.example.cfg to "
                           "build/master.cfg and enter your server address and port.")
    child = await asyncio.create_subprocess_exec(str(exe), "--bind", "0.0.0.0" if lan else LOOPBACK,
              "--port", str(port), "--fill", str(fill), "--goal", str(goal), cwd=BUILD)
    try:
        for _ in range(150):
            await asyncio.sleep(.05)
            if child.returncode is not None:
                raise RuntimeError("Game server stopped. Check the assets and whether the port is busy.")
            try:
                _, writer = await asyncio.open_connection(LOOPBACK, port)
            except ConnectionRefusedError:
                continue
            writer.close()
            await writer.wait_closed()
            await asyncio.sleep(.1)
            if child.returncode is None:
                break
        else:
            raise RuntimeError("Game server did not start in time")
        yield port
    finally:
        await stop(child)


def proton(env):
    steam = Path(env.get("STEAM_COMPAT_CLIENT_INSTALL_PATH", Path.home() / ".local/share/Steam"))
    if "PROTON_DIR" in env:
        dirs = [Path(env["PROTON_DIR"]).expanduser()]
    else:
        dirs = [steam / "compatibilitytools.d/Proton-GE Latest",
                steam / "steamapps/common/Proton 10.0",
                steam / "steamapps/common/Proton - Experimental"]
    for folder in dirs:
        if (folder / 'proton').is_file():
            prefix = ROOT / "work/proton-client"
            prefix.mkdir(parents=True, exist_ok=True)
            env.update(STEAM_COMPAT_DATA_PATH=str(prefix),
                       STEAM_COMPAT_CLIENT_INSTALL_PATH=str(steam), SteamAppId="0")
            return [str(folder.resolve() / "proton"), "run"]
    raise RuntimeError("Set PROTON_DIR to the folder containing the proton executable")


async def launch(a):
    env = os.environ.copy()
    cmd = proton(env) if a.proton else []
    exe = BUILD / ("sa2-client.exe" if WINDOWS or a.proton else "sa2-client")
    if not exe.is_file() or not (BUILD / "assets/menu/lobby.rgba").is_file():
        raise RuntimeError("Game files are missing. See the build instructions in README.md")
    async with AsyncExitStack() as stack:
        host = a.connect or LOOPBACK
        if a.fly or a.tls_name:
            target = a.fly + ".fly.dev" if a.fly else a.connect
            host = LOOPBACK
            port = await stack.enter_async_context(tls_relay(target, a.port or 7443, server_name=a.tls_name))
        elif a.connect:
            port = a.port or 7450
        else:
            port = await stack.enter_async_context(host_game(a.port, a.lan, a.fill, a.goal))
        cmd.extend([str(exe), "--host", host, "--port", str(port)])
        for flag in ("map", "character", "name", "room", "width", "height", "sensitivity", "seconds", "capture"):
            value = getattr(a, flag)
            if value is not None:
                cmd.extend(["--" + flag, str(value)])
        for flag in ("demo", "quick", "max_graphics", "uncapped"):
            if getattr(a, flag):
                cmd.append("--"+flag.replace("_", "-"))
        child = await asyncio.create_subprocess_exec(*cmd, cwd=BUILD, env=env)
        try:
            return await child.wait()
        finally:
            await stop(child)


if __name__ == "__main__":
    try:
        sys.exit(asyncio.run(launch(arguments())))
    except (RuntimeError, OSError, ValueError) as exc:
        sys.exit(f"SA2 launcher error. {exc}")
    except KeyboardInterrupt:
        sys.exit(130)
