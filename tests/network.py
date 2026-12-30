"""Black-box test of the replacement protocol and actual Warehouse server."""
from contextlib import ExitStack
from pathlib import Path
import socket
import subprocess
import time
import sys
import os

build = Path(os.environ.get("SA2_TEST_DATA", Path(__file__).resolve().parents[1] / "build"))
with socket.socket() as reservation:
    reservation.bind(('127.0.0.1', 0))
    address = reservation.getsockname()
with ExitStack() as stack:
    exe = os.environ.get("SA2_TEST_SERVER", "sa2-server.exe" if sys.platform=="win32" else "sa2-server")
    server = subprocess.Popen([str(build / exe),
                               '--port', str(address[1])], cwd=build)
    stack.callback(server.wait, 5)
    stack.callback(server.terminate)

    def join(room, name):
        for _ in range(60):
            try:
                sock = stack.enter_context(socket.create_connection(address, 2))
                break
            except ConnectionRefusedError:
                time.sleep(.05)
        else:
            raise RuntimeError('Server did not start')
        stream = stack.enter_context(sock.makefile('rb'))
        def expect(tag):
            for _ in range(40):
                row = stream.readline().split()
                assert row, f'connection ended before {tag}'
                if row[0]==tag:
                    return row
            raise AssertionError(tag)

        sock.sendall(f'SA2R4 {name}\nCQ_CreateRoom {room} 1 -1\n'.encode())
        pid = expect(b'W')[1]
        created = expect(b'SA_CreateRoom')
        assert created[2:]==[b'0', b'1']
        sock.sendall(b'CQ_JoinRoom '+created[1]+b'\n')
        joined=expect(b'SA_JoinRoom')
        if joined[3]==pid:
            sock.sendall(b'CQ_StartBattle\n')
        start=expect(b'SN_StartBattle')
        assert start[4:]==[b'Final_WareHouse_P',b'SA2Game.SA2TeamGame',b'100',b'600']
        sock.sendall(b'CQ_ReadyBattleSuccess '+start[2]+b'\n')
        assert expect(b'SA_ReadyBattleSuccess')[1]==b'0'
        return sock, stream

    def until(stream, condition):
        for _ in range(70):
            line = stream.readline()
            assert line, 'unexpected disconnect'
            if line.startswith(b'S ') and condition(line):
                return line.split()
        raise AssertionError('snapshot timeout')

    s1, a = join('test', 'Alice')
    until(a, lambda line: b'AI-1' in line)
    s2, b = join('test', 'Bob')
    other, c = join('other', 'Claire')
    snap = until(a, lambda line: b'Bob' in line)
    assert b'AI-1' not in snap and b'Alice' in snap and b'Claire' not in snap
    assert b'Alice' not in until(c, lambda line: b'Claire' in line)
    observer = stack.enter_context(socket.create_connection(address, 2))
    observer.sendall(b'SA2R4 Observer\nCQ_RoomList test\n')
    listing = stack.enter_context(observer.makefile('rb'))
    assert listing.readline().startswith(b'W ')
    roster = listing.readline().split()
    assert roster[:6] == [b'SA_RoomList', b'1', b'0', b'0', b'100', b'2']
    assert b'Alice' in roster and b'Bob' in roster and b'Claire' not in roster
    s1.sendall(b'CQ_Radio 23\n')
    for _ in range(40):
        if a.readline().startswith(b'SN_Radio '):
            break
    else:
        raise AssertionError("missing radio confirmation")
    assert b'SN_Radio' not in b''.join(b.readline() for _ in range(5))
    assert b'SN_Radio' not in b''.join(c.readline() for _ in range(5))
    s1.sendall(b'CQ_Chat Warehouse ready\n')
    for _ in range(40):
        if b.readline()==b'SN_Chat Alice Warehouse ready\n':
            break
    else:
        raise AssertionError("room message missing")
    assert b'SN_Chat' not in b''.join(c.readline() for _ in range(6))
    observer.sendall(b'CQ_ListRooms\n')
    rows = listing.readline().split()
    assert rows[:2]==[b'SA_ListRooms', b'2'] and len(rows)==20
    rooms = {rows[i+1]: rows[i:i+9] for i in (2,11)}
    assert rooms[b'test'][2:5]==[b'1', b'2', b'0']
    assert rooms[b'other'][2:5]==[b'1',b'1',b'1']
    observer.sendall(b'CQ_JoinRoom 99999 0\n')
    assert listing.readline().split()[2]==b'-1'
    observer.sendall(b'CQ_JoinRoom '+rooms[b'other'][0]+b' 1\n')
    assert listing.readline().split()[2]==b'0'
    assert b'Observer' in until(c,lambda line:b'Observer' in line)
    x = float(snap[11])
    for i in range(1, 18):
        s1.sendall(f'I {i} 65 0 0\n'.encode())
        time.sleep(.017)
    snap = until(b, lambda line: b'Alice 17 ' in line)
    assert float(snap[11]) > x + 20 and int(snap[21]) < 30
    s2.sendall(b'I 1 1 nan 0\n')
    until(a, lambda line: b'AI-1' in line and b'Bob' not in line)
    assert server.poll() is None
    print('room isolation, movement, firing, player replacement and disconnect passed')
