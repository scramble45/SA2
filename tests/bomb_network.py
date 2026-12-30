"""Opt-in 3Supply directory and round traffic on the local server."""
from contextlib import ExitStack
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
