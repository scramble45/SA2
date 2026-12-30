"""Opt-in 3Supply directory and round traffic on the local server."""
from contextlib import ExitStack
from pathlib import Path
import os
import socket
import subprocess
import time


def expect(conn, tag):
    for _ in range(2000 if tag == "SN_EndBattle" else 100):
        line = conn.readline().decode().split()
        assert line, tag
        if line[0] == tag:
            return line
    raise AssertionError(tag)


with ExitStack() as stack:
    with socket.socket() as reservation:
        reservation.bind(('127.0.0.1', 0))
        address = reservation.getsockname()
    proc = subprocess.Popen([os.environ.get('SA2_BOMB_SERVER', 'build/sa2-server'), '--port', str(address[1]), '--assets', 'build/assets',
                             '--bomb-sites', 'build/objectives'])
    stack.callback(proc.wait, 5)
    stack.callback(proc.terminate)

    def connect(name, bomb=True):
        for _ in range(100):
            try:
                sock = stack.enter_context(socket.create_connection(address, 3))
                break
            except ConnectionRefusedError:
                time.sleep(.05)
        else:
            raise RuntimeError('Server startup failed')
        stream = stack.enter_context(sock.makefile('rwb', buffering=0))
        stream.write(f'SA2R4 {name}\n'.encode())
        assert 'B1' in expect(stream, 'W')
        if bomb:
            stream.write(b'CQ_Bomb1 1\n')
        return stream

    multi = connect('Multi', False)
    legacy = connect('Older')
    multi.write(b'CQ_Bomb1 2\nCQ_CreateRoom Invalid 1 -1\n')
    assert expect(multi, 'SA_CreateRoom')[2] == '-1'
    for map_id, code in [(3, 'Duo'), (4, '3Supply'), (5, 'ASupply'), (8, 'Mansion'),
                         (10, 'RadarSite'), (11, 'Salvatore'), (13, 'Waterfall')]:
        multi.write(f'CQ_CreateRoom Map{map_id} {map_id} -1\n'.encode())
        created = expect(multi, 'SA_CreateRoom')
        assert created[2:] == ['0', str(map_id)]
        number = created[1]
        multi.write(f'CQ_JoinRoom {number}\n'.encode())
        assert expect(multi, 'SA_JoinRoom')[2] == '0'
        rows = Path(f'build/objectives/{code}.txt').read_text().splitlines()
        expected = sorted([float(x) for x in row.split()] for row in rows)
        actual = sorted([float(x) for x in expect(multi, 'SN_BombSite')[1:]] for _ in rows)
        assert len(rows) and all(abs(x-y) < .001 for a, b in zip(actual, expected)
                                 for x, y in zip(a, b, strict=True))
        legacy.write(b'CQ_ListRooms\n')
        assert expect(legacy, 'SA_ListRooms')[1] == ('1' if map_id == 4 else '0')
        if map_id != 4:
            legacy.write(f'CQ_JoinRoom {number} -1\n'.encode())
            assert expect(legacy, 'SA_JoinRoom')[2] == '-1'
        multi.write(b'CQ_LeaveRoom\n')
        expect(multi, 'SA_LeaveRoom')
    print('All seven Bomb Mission maps replicate exact site tables and isolate B1 clients')
    # Opt-in playlists must not admit clients that cannot reload maps in place.
    rotating = connect('Rotating', False)
    rotating.write(b'CQ_Bomb1 2\nCQ_R1 4 4 1\nCQ_CreateRoom Tour 4 -1\n')
    assert expect(rotating, 'SA_CreateRoom')[2] == '-1'
    rotating.write(b'CQ_R1 4 4 3\nCQ_CreateRoom Tour 4 -1\n')
    tour = expect(rotating, 'SA_CreateRoom')[1]
    rotating.write(f'CQ_JoinRoom {tour}\n'.encode())
    joined = expect(rotating, 'SA_JoinRoom')
    assert joined[2] == '0'
    legacy.write(f'CQ_ListRooms\nCQ_JoinRoom {tour} -1\n'.encode())
    assert expect(legacy, 'SA_ListRooms')[1] == '0'
    assert expect(legacy, 'SA_JoinRoom')[2] == '-1'
    for first, second, code in [(4, 3, 'Duo'), (3, 4, '3Supply')]:
        visitor = connect('Visitor', False)
        visitor.write(f'CQ_Bomb1 2\nCQ_R1 {first}\nCQ_JoinRoom {tour} -1\n'.encode())
        assert expect(visitor, 'SA_JoinRoom')[2] == '0'
        visitor.write(b'CQ_ChangePlayerState Ready\n')
        expect(visitor, 'SN_ChangePlayerOption')
        rotating.write(b'CQ_StartBattle\n')
        start = expect(rotating, 'SN_StartBattle')
        for peer in (rotating, visitor):
            peer.write(f'CQ_ReadyBattleSuccess {start[2]}\n'.encode())
            assert expect(peer, 'SA_ReadyBattleSuccess')[1] == '0'
        expect(rotating, 'B1')
        visitor.write(b'CQ_LeaveRoom\n')
        expect(visitor, 'SA_LeaveRoom')
        expect(rotating, 'SN_EndBattle')
        assert expect(rotating, 'SN_ModifyRoom')[1] == str(second)
        rotating.write(f'CQ_RoomCurrent\nCQ_MapLoaded {second}\n'.encode())
        rows = Path(f'build/objectives/{code}.txt').read_text().splitlines()
        actual = sorted([float(x) for x in expect(rotating, 'SN_BombSite')[1:]] for _ in rows)
        expected = sorted([float(x) for x in row.split()] for row in rows)
        assert all(abs(x-y) < .001 for a, b in zip(actual, expected, strict=True)
                   for x, y in zip(a, b, strict=True))
        assert expect(rotating, 'SA_JoinRoom') == joined
        visitor.write(b'CQ_R1 0\nCQ_ListRooms\n')
        assert expect(visitor, 'SA_ListRooms')[1:5] == ['1', tour, 'Tour', str(second)]
    rotating.write(b'CQ_LeaveRoom\n')
    expect(rotating, 'SA_LeaveRoom')
    print('Bomb rotation, site reload, legacy isolation and playlist wrap passed')
    host = connect('Red')
    host.write(b'CQ_CreateRoom Objective 4 -1\n')
    room = expect(host, 'SA_CreateRoom')[1]
    host.write(f'CQ_JoinRoom {room}\n'.encode())
    assert expect(host, 'SA_JoinRoom')[2] == '0'
    old = connect('Legacy', False)
    old.write(f'CQ_ListRooms\nCQ_JoinRoom {room} -1\n'.encode())
    assert expect(old, 'SA_ListRooms')[1] == '0'
    assert expect(old, 'SA_JoinRoom')[2] == '-1'
    host.write(b'CQ_StartBattle\n')
    assert expect(host, 'SA_StartBattleFail')[1] == '-2'
    guest = connect('Blue')
    guest.write(f'CQ_ListRooms\nCQ_JoinRoom {room} -1\n'.encode())
    assert expect(guest, 'SA_ListRooms')[1:7] == ['1', room, 'Objective', '4', '1', '0']
    assert expect(guest, 'SA_JoinRoom')[2] == '0'
    guest.write(b'CQ_ChangePlayerState Ready\n')
    expect(guest, 'SN_ChangePlayerOption')
    host.write(b'CQ_StartBattle\n')
    start = expect(host, 'SN_StartBattle')
    assert start[-3:] == ['SA2Game.SA2TeamBombGame', '5', '140']
    for peer in [host, guest]:
        peer.write(f'CQ_ReadyBattleSuccess {start[2]}\n'.encode())
        assert expect(peer, 'SA_ReadyBattleSuccess')[1] == '0'
    host.write(b'I 1 16384 0 -1.5\n')
    for peer in [host, guest]:
        state = expect(peer, 'B1')
        while int(state[1]) == 0:
            state = expect(peer, 'B1')
        assert int(state[3]) + int(state[1]) == 8400
        assert state[2] == '1' and state[4:6] == ['0', '2'] and state[-1] == '0'
        snap = expect(peer, 'S')
        assert snap[1] == state[1] and snap[2:7] == ['0', '0', '5', '0', '2']
    guest.write(b'CQ_ADS1 0\n')
    host.write(b'CQ_ADS1 2\n')
    for _ in range(60):
        snap = expect(guest, 'S')
        if 'ADS1' in snap and snap[-2:] == ['1', '1']:
            break
    else:
        raise AssertionError('Remote sight was not aimed')
    # The observer must see the rifle lower for a pistol and stay down
    # after the M4A1 finishes drawing without another aim request.
    host.write(b'I 2 1024 0 0\n')
    for _ in range(30):
        snap = expect(guest, 'S')
        if snap[-3:] == ['ADS1', '1', '0']:
            break
    else:
        raise AssertionError('Pistol selection did not lower the optic')
    assert snap[33] == '1', 'Expected USP45'
    host.write(b'I 3 512 0 0\n')
    start_tick = int(snap[1])
    while int(snap[1]) < start_tick + 100:
        snap = expect(guest, 'S')
        assert snap[-3:] == ['ADS1', '1', '0'], 'Stale aim after re-equipping rifle'
    assert snap[33] == '0' and float(snap[34]) == 0, 'M4A1 must finish drawing'
    host.write(b'CQ_ADS1 2\n')
    for _ in range(30):
        if expect(guest, 'S')[-3:] == ['ADS1', '1', '1']:
            break
    else:
        raise AssertionError('Could not re-aim after switching')
    host.write(b'CQ_ADS1 1\n')
    for _ in range(30):
        if expect(guest, 'S')[-3:] == ['ADS1', '1', '0']:
            break
    else:
        raise AssertionError('Remote sight was not lowered')
    print('ADS1 observer received the raised and lowered M4A1 sight')
    print('Opt-in directory, legacy isolation, readiness and synchronized round clocks passed')
    host.write(b'CQ_LeaveRoom\n')
    expect(host, 'SA_LeaveRoom')
    assert expect(guest, 'SN_EndBattleBegin')[1] == start[2]
    assert expect(guest, 'S')[2:4] == ['0', '0']
    expect(guest, 'SN_EndBattle')
    guest.write(b'CQ_RoomCurrent\n')
    current = expect(guest, 'SN_RoomCurrent')
    assert current[2:4] == ['0', '1'] and current[1] == current[4] and current[-1] == 'Wait'
    replacement = connect('Replacement')
    replacement.write(f'CQ_JoinRoom {room} -1\n'.encode())
    assert expect(replacement, 'SA_JoinRoom')[2] == '0'
    replacement.write(b'CQ_ChangePlayerState Ready\n')
    expect(replacement, 'SN_ChangePlayerOption')
    guest.write(b'CQ_StartBattle\n')
    assert expect(guest, 'SN_StartBattle')[2] != start[2]
    print('Empty team ended battle, transferred captain and reopened room for a new series')
