"""Black-box test of the replacement protocol and actual Warehouse server."""
from contextlib import ExitStack
from pathlib import Path
import socket
import subprocess
import time
import sys
import os
import tempfile

build = Path(os.environ.get("SA2_TEST_DATA", Path(__file__).resolve().parents[1] / "build"))
with ExitStack() as stack:
    exe = os.environ.get("SA2_TEST_SERVER", "sa2-server.exe" if sys.platform=="win32" else "sa2-server")

    def launch(*args):
        with socket.socket() as reservation:
            reservation.bind(('127.0.0.1', 0))
            target = reservation.getsockname()
        process = subprocess.Popen([str(build / exe), '--port', str(target[1]), *args], cwd=build)
        stack.callback(process.wait, 5)
        stack.callback(process.terminate)
        return process, target

    server, address = launch()

    def expect(stream, tag, limit=40):
        for _ in range(limit):
            row = stream.readline().split()
            assert row, f'connection ended before {tag}'
            if row[0] == tag:
                return row
        raise AssertionError(tag)

    def join(room, name, target=address, goal=100, opening=b'', primary='', secondary='', melee=''):
        for _ in range(60):
            try:
                sock = stack.enter_context(socket.create_connection(target, 2))
                break
            except ConnectionRefusedError:
                time.sleep(.05)
        else:
            raise RuntimeError('Server did not start')
        stream = stack.enter_context(sock.makefile('rb'))
        option = f'CQ_Primary {primary}\n' if primary else ''
        if melee:
            option = f'CQ_WX1\nCQ_Melee {melee}\n' + option
        if primary == 'CM901':
            option = 'CQ_CM1\n' + option
        if primary == 'MP5':
            option = 'CQ_MP5\n' + option
        if secondary:
            option += f'CQ_MG1\nCQ_PT1\nCQ_Secondary {secondary}\n'
        sock.sendall(f'SA2R4 {name}\n{option}CQ_CreateRoom {room} 1 -1\n'.encode())
        welcome = expect(stream, b'W')
        assert b'VT1' in welcome
        assert b'SP1' in welcome and b'BW1' in welcome and b'BI1' in welcome and b'BD1' in welcome and b'KI1' in welcome and b'KA1' in welcome
        if target == address and (build / 'assets/hit-nodes/Male.nodes').is_file():
            assert b'HN1' in welcome
        if target == address and (build / 'assets/cover.txt').is_file():
            assert b'WP1' in welcome
        pid = welcome[1]
        created = expect(stream, b'SA_CreateRoom')
        assert created[2:]==[b'0', b'1']
        sock.sendall(b'CQ_JoinRoom '+created[1]+b'\n')
        joined=expect(stream, b'SA_JoinRoom')
        if joined[3]==pid:
            sock.sendall(b'CQ_StartBattle\n')
        start=expect(stream, b'SN_StartBattle')
        assert start[4:]==[b'Final_WareHouse_P',b'SA2Game.SA2TeamGame',str(goal).encode(),b'600']
        sock.sendall(b'CQ_ReadyBattleSuccess '+start[2]+b'\n'+opening)
        assert expect(stream, b'SA_ReadyBattleSuccess')[1]==b'0'
        return sock, stream

    def until(stream, condition):
        for _ in range(70):
            line = stream.readline()
            assert line, 'unexpected disconnect'
            if line.startswith(b'S ') and condition(line):
                return line.split()
        raise AssertionError('snapshot timeout')

    # Lobby traffic is explicit, attributed by the server and separate from room chat.
    def listen(name):
        for _ in range(60):
            try:
                peer = stack.enter_context(socket.create_connection(address, 2))
                break
            except ConnectionRefusedError:
                time.sleep(.05)
        else:
            raise RuntimeError('Server did not start')
        reader = stack.enter_context(peer.makefile('rb'))
        peer.sendall(b'SA2R4 ' + name + b'\nCQ_Lobby\n')
        assert b'LC1' in expect(reader, b'W')
        return peer, reader

    one, inbox = listen(b'Mika')
    assert expect(inbox, b'SA_Lobby') == [b'SA_Lobby', b'1']
    two, other_inbox = listen(b'Rio')
    assert expect(other_inbox, b'SA_Lobby') == [b'SA_Lobby', b'2']
    one.sendall(b'CQ_LobbyChat meet in Mansion\n' * 4)
    for reader in (inbox, other_inbox):
        for _ in range(3):
            assert reader.readline() == b'SN_LobbyChat Mika meet in Mansion\n'
    assert inbox.readline() == b'SA_LobbySlow\n'
    two.sendall(b'CQ_Lobby\n')
    assert other_inbox.readline() == b'SA_Lobby 2\n'
    for peer in (inbox, one, other_inbox, two):
        peer.close()

    for code, (name, rounds, spare) in enumerate([('DesertEagle', 7, 35), ('Anaconda', 6, 30),
                                                   ('B93R', 15, 45)], 1):
        side, stream = join('Pistol' + name, 'User', secondary=name)
        field = [b'PT1', str(code).encode()]
        assert expect(stream, b'S')[-2:] == field
        side.sendall(b'I 1 1024 0 0\n')
        selected = until(stream, lambda line: line.split()[33] == b'1')
        assert selected[-2:] == field and list(map(int, selected[21:23])) == [rounds, spare]
        side.close()
        stream.close()
    for gun, blade, wx, ammo in [('M249', 'CombatKnife', 21, (100, 300)),
                                  ('M870', 'TigerStripe', 38, (8, 40)),
                                  ('RPG7', 'Axe', 59, (1, 99))]:
        peer, stream = join('WX' + gun, 'User', primary=gun, melee=blade)
        row = expect(stream, b'S')
        assert row[-3:] == [b'WX1', str(wx).encode(), b'0'] and tuple(map(int, row[21:23])) == ammo
        peer.sendall(b'I 1 1536 0 0\n')
        row = until(stream, lambda line: line.split()[33] == b'2')
        assert row[-3:] == [b'WX1', str(wx).encode(), b'0']
        peer.close()
        stream.close()
    rifle, rifle_stream = join('Sight', 'CMUser', primary='CM901', secondary='B93R')
    ready = expect(rifle_stream, b'S')
    assert ready[21:23] == [b'30', b'150'] and ready[-4:] == [b'CM1', b'1', b'PT1', b'3']
    observed = int(ready[1])
    rifle.sendall(f'CQ_ADS1 2\nI 1 64 0 0 VT1 {observed}\n'.encode())
    until(rifle_stream, lambda line: b'CM1 1 PT1 3 ADS1 1 1' in line and int(line.split()[21]) < 30)
    observer, observer_stream = join('Sight', 'Legacy')
    assert b'CM1' not in expect(observer_stream, b'S')
    observer.sendall(b'CQ_CM1\n')
    until(observer_stream, lambda line: b'CM1 1' in line)
    for peer in (observer_stream, observer, rifle_stream, rifle):
        peer.close()
    smg, smg_stream = join('compact', 'SmgUser', primary='MP5', secondary='Magnum')
    ready = expect(smg_stream, b'S')
    assert ready[21:23] == [b'30', b'120'] and ready[-4:] == [b'MG1', b'1', b'MP5', b'1']
    smg.sendall(b''.join(f'I {seq} 64 0 0\n'.encode() for seq in range(1, 7)))
    until(smg_stream, lambda line: b'MP5 1' in line and int(line.split()[21]) <= 27)
    smg.close()
    smg_stream.close()
    s1, a = join('test', 'Alice', primary='AK47')
    until(a, lambda line: b'AI-1' in line)
    s2, b = join('test', 'Bob', primary='M16')
    other, c = join('other', 'Claire', primary='TRG21', secondary='Magnum')
    other.sendall(b'CQ_SR1\nI 1 2048 0 0\n')
    zoom = until(c, lambda line: b'SR1 1 1 0' in line)
    assert b'SS1' not in zoom
    other.sendall(b'CQ_SS1\n')
    assert zoom[21:23] == [b'5', b'25']
    other.sendall(b'I 2 0 0 0\nI 3 2048 0 0\n')
    until(c, lambda line: b'SR1 1 0 1 SS1 0' in line)
    other.sendall(b'I 4 64 0 0\nI 5 0 0 0\n')
    assert until(c, lambda line: b'SR1 1 0 0 SS1 1' in line)[21] == b'4'
    until(c, lambda line: b'SR1 1 0 1' in line)
    assert zoom[-2:] == [b'MG1', b'1']
    other.sendall(b'I 6 1024 0 0\n')
    until(c, lambda line: line.split()[21:23] == [b'8', b'40'] and b'MG1 1' in line)
    print('Magnum secondary and simultaneous sniper loadout passed')
    print('TRG21 magazine, two zoom levels and bolt cycle passed')
    snap = until(a, lambda line: b'Bob' in line)
    assert snap[-2:] == [b'AK', b'1']
    assert until(b, lambda line: b'Alice' in line)[-2:] == [b'AK', b'1']
    s2.sendall(b'CQ_M16\n')
    assert until(b, lambda line: b'M16' in line)[-4:] == [b'AK', b'1', b'M16', b'2']
    assert until(a, lambda line: b'Bob' in line)[-2:] == [b'AK', b'1']
    assert b'AI-1' not in snap and b'Alice' in snap and b'Claire' not in snap
    assert b'Alice' not in until(c, lambda line: b'Claire' in line)
    observer = stack.enter_context(socket.create_connection(address, 2))
    observer.sendall(b'SA2R4 Observer\nCQ_RoomList test\n')
    listing = stack.enter_context(observer.makefile('rb'))
    assert listing.readline().startswith(b'W ')
    roster = listing.readline().split()
    assert roster[:6] == [b'SA_RoomList', b'1', b'0', b'0', b'100', b'2']
    assert b'Alice' in roster and b'Bob' in roster and b'Claire' not in roster
    s2.sendall(b'CQ_HS1\n')
    s1.sendall(b'CQ_Radio 4\n')
    assert expect(a, b'SN_Radio')[-1] == b'4'
    for _ in range(30):
        packet = b.readline()
        assert b'SN_Radio' not in packet
        if b' HS1 ' in packet:
            assert packet.split()[-4:-1] == [b'HS1', b'1', b'8']
            break
    else:
        raise AssertionError('missing opposing hold gesture')
    assert b'HS1' not in expect(a, b'S')
    assert b'HS1' not in expect(c, b'S')
    until(b, lambda line: b'HS1' not in line)
    print('Visible hold signal, team radio privacy, expiry and legacy compatibility passed')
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
    s1.sendall(b'CQ_BulletWhip\nCQ_Spread\n')
    x = float(snap[11])
    for i in range(1, 18):
        s1.sendall(f'I {i} 65 0 0\n'.encode())
        time.sleep(.017)
    snap = until(b, lambda line: b'Alice 17 ' in line)
    assert float(snap[11]) > x + 20 and int(snap[21]) < 30

    assert b'SP1' not in snap
    owner = until(a, lambda line: b'Alice 17 ' in line and b'SP1' in line)
    assert owner[-7:-4] == [b'AK', b'1', b'SP1']
    assert 0 <= float(owner[-4]) <= 2 and 0 < float(owner[-3]) <= 1
    assert owner[-2] in (b'0', b'1') and owner[-1] in (b'0', b'1')

    # Reuse the same TCP connection. The old room's queued jump and high
    # sequence must not affect the first command after rejoining.
    s1.sendall(b'I 18 16 0 0\nI 19 65 0 0\nCQ_LeaveRoom\nCQ_JoinRoom ' + rooms[b'test'][0] + b' -1\n')
    expect(a, b'SA_LeaveRoom')
    assert expect(a, b'SA_JoinRoom')[2] == b'0'
    battle = expect(a, b'SN_StartBattle')[2]
    s1.sendall(b'CQ_ReadyBattleSuccess ' + battle + b'\nI 1 0 0 0\n')
    assert expect(a, b'SA_ReadyBattleSuccess')[1] == b'0'
    snap = until(a, lambda line: b'Alice 1 ' in line)
    assert snap[28] == b'1' and int(snap[21]) == 30 and b'AK' not in snap
    s2.sendall(b'I 1 1 nan 0\n')
    until(a, lambda line: b'AI-1' in line and b'Bob' not in line)
    assert server.poll() is None
    print('room isolation, movement, firing, player replacement and disconnect passed')

    # A tiny fixture gives deterministic landing and sight lines for a
    # one-point rematch. It leaves the packaged Warehouse data untouched.
    fixture = Path(stack.enter_context(tempfile.TemporaryDirectory()))
    (fixture / 'warehouse.txt').write_text(
        'box -500 -500 -100 500 500 0\nspawn 0 0 0 31 0\nspawn 1 140 0 0 0\n')
    arena, local = launch('--assets', str(fixture), '--goal', '1', '--fill', '0')

    # Stack three enemies at the fixture's only blue start. Each fires
    # down to leave spawn protection. The shooter steps clear of teammates.
    shooter, feed = join('stacked', 'Pump', local, 1, primary='M870', melee='Axe')
    group = [join('stacked', f'Stack{i}', local, 1, b'CQ_KillAwards\nI 1 64 0 -1.54\nI 2 0 0 0\n'
                  if i % 2 == 0 else b'') for i in range(5)]
    until(feed, lambda line: int(line.split()[1]) >= 20 and
          all(f'Stack{i} 2 '.encode() in line for i in (0, 2, 4)))
    shooter.sendall(b'CQ_KillAwards\n' + b''.join(f'I {i} 1 0 0\n'.encode() for i in range(1, 6))
                    + b'I 6 0 0 0\n')
    until(feed, lambda line: float(line.split()[11]) > 25 and float(line.split()[14]) == 0)
    shooter.sendall(b'I 7 64 0 0\n')
    for reader in (feed, group[0][1]):
        flags, victims = [], []
        for _ in range(80):
            row = reader.readline().split()
            assert row, 'stacked kill test disconnected'
            if row[0] == b'SN_KillAwards':
                flags.append(int(row[1]))
            elif row[0] == b'K':
                assert row[1] == b'Pump'
                victims.append(row[2])
            elif row[0] == b'S' and int(row[5]):
                assert row[2:4] == [b'1', b'0'] and row[23] == b'3'
                break
        else:
            raise AssertionError('no stacked kill result')
        assert sorted(victims) == [b'Stack0', b'Stack2', b'Stack4'], victims
        # First Blood, Head, Double and Multi go only to the shooter.
        expected = (1 << 12) | (1 << 1) | (1 << 3) | (1 << 4)
        assert flags == ([expected] if reader is feed else []), flags
    for peer, reader in [(shooter, feed), *group]:
        reader.close()
        peer.close()
    print('One M870 shell delivered three kills and private combo flags at the team goal')

    # Spawn 31 units above the floor. The sixth tick's jump is in the air.
    # The player lands by tick 13, inside the nine-tick input gap allowance.
    # Replaying Jump on missing ticks would send this player back into the air.
    opening = b''.join(f'I {i} {16 if i == 6 else 0} 0 0\n'.encode() for i in range(1, 7))
    leader, first = join('rematch', 'Leader', local, 1, opening)
    snap = until(first, lambda line: int(line.split()[1]) >= 20)
    assert snap[10] == b'6' and snap[28] == b'1' and float(snap[13]) == 0

    # Eight queued samples retain the jump tap in the trimmed prefix.
    leader.sendall(b'I 7 16 0 0\n' + b''.join(f'I {i} 0 0 0\n'.encode() for i in range(8, 15)))
    snap = until(first, lambda line: b'Leader 14 ' in line)
    assert snap[28] == b'0' and float(snap[16]) > 0
    until(first, lambda line: line.split()[28] == b'1')

    # Shoot the floor once to end spawn protection, then let the
    # captain finish the match with unconsumed movement still in the queue.
    guest, second = join('rematch', 'Guest', local, 1)
    guest.sendall(b'CQ_BulletWhip\nCQ_BulletImpact\nCQ_BulletDecal\nCQ_KnifeImpact\nI 30 64 0 -1.54\n')
    impact = expect(second, b'SN_BulletImpact')
    assert len(impact) == 8
    x, y, z, dx, dy, dz, travel = map(float, impact[1:])
    assert abs(z) < .001 and abs(108 + dz * travel) < .001
    assert abs(x - 140 - dx * travel) < .001 and abs(y - dy * travel) < .001
    until(first, lambda line: b'Guest 30 ' in line)
    leader.sendall(b'CQ_KillAwards\nI 15 64 0 0\nI 16 16 0 0\nI 17 1 0 0\n')
    whip = expect(second, b'SN_BulletWhip')
    assert len(whip) == 4
    x, y, z = map(float, whip[1:])
    # The server rolls spread after the jump. The ear offset must be
    # perpendicular to the actual ray, not the player's nominal +X aim.
    assert x*x + y*y + z*z < 100**2 and x + 140 > 0
    assert abs(x*(140+x) + y*y + z*(44+z)) < .05, whip
    print('Enemy flyby delivered at the ear-relative closest point')
    previous = expect(first, b'SN_EndBattleBegin')[1]
    flags = int(expect(first, b'SN_KillAwards')[1])
    assert flags & (1 << 12), flags
    leader.sendall(b'CQ_EndBattle\nI 18 65 0 0\n')
    assert expect(first, b'SA_EndBattle')[1] == b'0'
    expect(first, b'SN_EndBattle', 150)
    guest.sendall(b'CQ_ChangePlayerState Ready\nCQ_RoomCurrent\n')
    assert b'Ready' in expect(second, b'SN_RoomCurrent', 180)
    leader.sendall(b'CQ_StartBattle\n')
    battle = expect(first, b'SN_StartBattle')[2]
    assert battle != previous
    leader.sendall(b'CQ_ReadyBattleSuccess ' + battle + b'\n')
    assert expect(first, b'SA_ReadyBattleSuccess')[1] == b'0'
    initial = expect(first, b'S')
    assert initial[10] == b'0' and initial[initial.index(b'Guest') + 1] == b'0'
    # Both a client restarting its counter and one retaining it are valid.
    leader.sendall(b'I 1 0 0 0\n')
    guest.sendall(b'CQ_ReadyBattleSuccess ' + battle + b'\nI 31 0 0 0\n')
    snap = until(first, lambda line: b'Leader 1 ' in line and b'Guest 31 ' in line)
    assert float(snap[11]) == 0 and int(snap[21]) == 30
    assert arena.poll() is None
    print('jump taps, missing input, rejoining and rematch sequencing passed')

    # Only the thrower opts into grenade replication. Throw at the floor
    # while the legacy peer is still spawn protected.
    leader.sendall(b'CQ_G400\n')
    for seq in range(2, 45):
        leader.sendall(f'I {seq} 8256 0 -1.54\n'.encode())
        time.sleep(.017)
    # A gap longer than the input timeout must not release the pin.
    for _ in range(50):
        row = first.readline().split()
        assert row and row[0] != b'G4E'
        if row[0] == b'G4' and row[5] == b'3':
            assert 0 <= int(row[6]) < 3
            break
    else:
        raise AssertionError('Server never held the grenade')
    leader.sendall(b'I 45 8192 0 -1.54\n')
    thrown = expect(first, b'G4E', 100)
    assert thrown[2] == b'0' and thrown[3] == initial[7]
    flight = expect(first, b'G4')
    assert flight[2] == b'2' and flight[4] == b'0' and flight[11] == b'1'
    assert flight[1] == thrown[1] and flight[5:7] == [b'4', b'9']
    assert flight[12:14] == [thrown[3], b'0']
    bounce = expect(first, b'G4E')
    assert bounce[2] == b'1'
    assert expect(first, b'G4')[1] == bounce[1]
    explosion = expect(first, b'G4E', 120)
    assert explosion[2] == b'2' and int(explosion[1])-int(thrown[1]) == 121
    killed = expect(first, b'G4E')
    assert killed[2] == b'4' and killed[3] == killed[4] == thrown[3]
    cleared = expect(first, b'G4')
    assert cleared[1] == explosion[1] and cleared[11] == b'0'
    for _ in range(120):
        row = second.readline().split()
        assert row and row[0] not in (b'G4E', b'G4')
        if row[0] == b'S' and int(row[1]) >= int(explosion[1]):
            assert row[19] == b'0' and row[2:4] == [b'0', b'0']
            break
    else:
        raise AssertionError('Legacy peer did not receive grenade outcome')
    print('G400 launch, trajectory, bounce, fuse, self damage and legacy replication passed')
