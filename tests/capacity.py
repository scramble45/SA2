"""Measure two full rooms on a private, local Linux instance of the release server."""
import argparse
import asyncio
from contextlib import AsyncExitStack
import math
import os
from pathlib import Path
import socket
import time

BUILD = Path(__file__).resolve().parents[1] / 'build'
LOCAL = '127.0.0.1'
PLAYERS = 32
FORWARD, LEFT, RIGHT, JUMP, FIRE, RESPAWN = 1, 4, 8, 16, 64, 4096


def usage(pid):
    status = Path(f'/proc/{pid}/status').read_text()
    high = int(status.split('VmHWM:')[1].split()[0])
    fields = Path(f'/proc/{pid}/stat').read_text().split()
    cpu = (int(fields[13]) + int(fields[14])) / os.sysconf('SC_CLK_TCK')
    return cpu, high


async def join(stack, port, i, arena):
    reader, writer = await asyncio.open_connection(LOCAL, port)
    stack.callback(writer.close)

    def send(msg):
        writer.write((msg + '\n').encode('ascii'))

    async def expect(tag):
        while data := await asyncio.wait_for(reader.readline(), 5):
            if data.startswith(tag):
                return data.split()
        raise RuntimeError('Client dropped during join')

    send(f'SA2R4 Test{i}\nCQ_CreateRoom bench{i // 16} {arena} {i % 2}')
    number = (await expect(b'SA_CreateRoom'))[1].decode()
    send('CQ_JoinRoom ' + number)
    joined = await expect(b'SA_JoinRoom')
    send('CQ_StartBattle' if joined[4] == b'0' else 'CQ_ChangePlayerState Ready')
    battle = await expect(b'SN_StartBattle')
    send('CQ_ReadyBattleSuccess ' + battle[2].decode())
    await expect(b'SA_ReadyBattleSuccess')
    return reader, send


async def measure(pid, clients, seconds, grenades):
    blasts = [0] * PLAYERS
    if grenades:
        for _, send in clients:
            send("CQ_G400")
    intervals = []
    packets = [0] * PLAYERS
    totals = [0] * PLAYERS
    # Wait for all join events and initial snapshots to drain before measuring.
    start = time.monotonic() + 1.5

    async def read(i, reader):
        last = None
        while data := await reader.readline():
            now = time.monotonic()
            if now < start:
                continue
            totals[i] += len(data)
            if data.startswith(b'G4E ') and data.split()[2] == b'2':
                blasts[i] += 1
            if data.startswith(b'S '):
                assert data.split(maxsplit=7)[6] == b'16'
                packets[i] += 1
                if last:
                    intervals.append((now - last) * 1000)
                last = now
        raise RuntimeError('Client dropped during simulation')

    reads = [asyncio.create_task(read(i, r)) for i, (r, _) in enumerate(clients)]
    try:
        for frame in range(90 + 60 * seconds):
            await asyncio.sleep(max(0, start + (frame - 90) / 60 - time.monotonic()))
            if frame == 90:
                cpu, _ = usage(pid)
                before = time.monotonic()
            for i, (_, send) in enumerate(clients):
                angle = math.remainder(i * .15 + frame * .009 + (i % 2) * math.pi, math.tau)
                keys = FORWARD | FIRE | RESPAWN | (LEFT if (frame // 65 + i) % 2 else RIGHT)
                if frame % 110 == 0:
                    keys |= JUMP
                if grenades and frame < 220:
                    # Hold all 32 pins until the measurement window begins.
                    keys = 8192 | (FIRE if frame < 95 else 0)
                send(f'I {frame + 1} {keys} {angle:.5f} -0.04')
        after, peak = usage(pid)
        elapsed = time.monotonic() - before
    finally:
        for task in reads:
            task.cancel()
        for result in await asyncio.gather(*reads, return_exceptions=True):
            if isinstance(result, Exception):
                raise result

    if not intervals:
        raise RuntimeError('No snapshot intervals observed')
    intervals.sort()
    print(f'{elapsed:.2f}s, server CPU {(after - cpu) * 100 / elapsed:.2f}% of a core, '
          f'peak RSS {peak / 1024:.1f} MiB, outbound {sum(totals) * 8 / elapsed / 1e6:.2f} Mbit/s, '
          f'min snapshots/s {min(packets) / elapsed:.2f}, '
          f'p99 gap {intervals[int(.99 * len(intervals))]:.2f} ms')
    assert min(packets) > seconds * 18
    if grenades:
        print(f'Grenade blasts received per player {min(blasts)}–{max(blasts)}')
        assert min(blasts) >= 16


async def run(maps, seconds, grenades):
    with socket.socket() as sock:
        sock.bind((LOCAL, 0))
        port = sock.getsockname()[1]
    server = await asyncio.create_subprocess_exec(
        './server-static', '--bind', LOCAL, '--port', str(port), '--fill', '0', '--goal', '500',
        cwd=BUILD, stdout=asyncio.subprocess.DEVNULL,
        env={k: v for k, v in os.environ.items() if k != 'SA2_ROOM'})
    async with AsyncExitStack() as stack:
        stack.push_async_callback(server.wait)
        stack.callback(server.terminate)
        for _ in range(100):
            try:
                _, probe = await asyncio.open_connection(LOCAL, port)
                probe.close()
                break
            except ConnectionRefusedError:
                await asyncio.sleep(.05)
        else:
            raise RuntimeError('Local server did not start')
        clients = [await join(stack, port, i, maps[i // 16]) for i in range(PLAYERS)]
        print(f'{PLAYERS} players on maps {maps}')
        await measure(server.pid, clients, seconds, grenades)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seconds', type=int, default=20)
    parser.add_argument('--maps', type=int, nargs=2, choices=range(1, 14), default=[1, 2])
    parser.add_argument('--grenades', action='store_true', help='start with simultaneous G400 throws')
    args = parser.parse_args()
    if args.grenades and args.seconds < 4:
        parser.error('Allow at least four seconds for grenade detonation')
    if args.seconds < 1:
        parser.error('Use a positive test duration')
    asyncio.run(run(args.maps, args.seconds, args.grenades))
