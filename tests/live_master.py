"""Opt-in post-deploy test. Create a disposable room, browse, join, play and leave."""
import argparse
import contextlib
import socket
import ssl
import uuid

args = argparse.ArgumentParser(description=__doc__)
args.add_argument('--hostname', required=True)
args.add_argument('--ip')
args.add_argument('--port', type=int, default=7443)
a = args.parse_args()
tls = ssl.create_default_context()
name = 'Check-' + uuid.uuid4().hex[:12]


def expect(peer, tag, condition=lambda row: True):
    for _ in range(180):
        line = peer.readline(16384)
        if not line:
            raise RuntimeError('Unexpected server disconnect waiting for ' + tag)
        row = line.decode('ascii').split()
        if row[0] == tag and condition(row):
            return row
    raise RuntimeError('Timed out waiting for ' + tag)


def send(peer, text):
    peer.write((text+'\n').encode('ascii'))
    peer.flush()


def connect(stack, nick):
    tcp = stack.enter_context(socket.create_connection((a.ip or a.hostname, a.port), 12))
    conn = stack.enter_context(tls.wrap_socket(tcp, server_hostname=a.hostname))
    print(conn.version(), a.hostname, a.port, flush=True)
    stream = stack.enter_context(conn.makefile('rwb'))
    send(stream, 'SA2R4 '+nick)
    welcome = expect(stream, 'W')
    if nick == 'CheckA':
        assert {'G4', 'SP1', 'M16', 'HN1', 'BW1', 'BI1', 'BD1', 'KI1', 'WP1', 'KA1', 'SR1', 'SS1', 'MG1', 'MP5', 'HS1'} <= set(welcome)
        send(stream, 'CQ_Spread')
        send(stream, 'CQ_G400')
        send(stream, 'CQ_BulletWhip')
        send(stream, 'CQ_BulletImpact')
        send(stream, 'CQ_BulletDecal')
        send(stream, 'CQ_KnifeImpact')
        send(stream, 'CQ_KillAwards')
    return stream


def ready(peer):
    battle = expect(peer, 'SN_StartBattle')
    assert battle[4] == 'Final_WareHouse_P'
    send(peer, 'CQ_ReadyBattleSuccess '+battle[2])
    assert expect(peer, 'SA_ReadyBattleSuccess')[1] == '0'


with contextlib.ExitStack() as sessions:
    alice = connect(sessions, 'CheckA')
    send(alice, 'CQ_SS1')
    send(alice, 'CQ_MG1')
    send(alice, 'CQ_MP5')
    send(alice, 'CQ_Primary MP5')
    send(alice, 'CQ_Secondary Magnum')
    send(alice, 'CQ_CreateRoom '+name+' 1 0')
    number = expect(alice, 'SA_CreateRoom')[1]
    send(alice, 'CQ_JoinRoom '+number)
    assert expect(alice, 'SA_JoinRoom')[2] == '0'
    send(alice, 'CQ_StartBattle')
    ready(alice)
    bob = connect(sessions, 'CheckB')
    send(bob, 'CQ_Primary TRG21')
    send(bob, 'CQ_SR1')
    send(bob, 'CQ_ListRooms')
    listing = expect(bob, 'SA_ListRooms')
    assert any(listing[i:i+3] == [number,name,'1'] for i in range(2,len(listing),9))
    send(bob, 'CQ_JoinRoom '+number+' 1')
    assert expect(bob, 'SA_JoinRoom')[2] == '0'
    ready(bob)
    send(bob, 'CQ_HS1')
    send(alice, 'CQ_Radio 4')
    gesture = expect(bob, 'S', lambda row: 'HS1' in row)
    assert gesture[-4:-1] == ['HS1', '1', '48']
    print('Remote MP5 hold signal passed.')
    send(alice, 'I 1 65 0 0')
    state = expect(bob, 'S', lambda row: 'CheckA' in row and 'CheckB' in row and row[10]=='1')
    assert 'HS1' not in state
    assert state[6]=='2' and int(state[21])<30
    assert 'SP1' not in state and 'MG1' not in state and 'MP5' not in state
    owner = expect(alice, 'S', lambda row: 'CheckB' in row and row[10] == '1')
    assert owner[-9:-5] == ['MG1', '1', 'MP5', '1'] and owner[22] == '120'
    assert owner[-5] == 'SP1' and (float(owner[-3]) > 0 or owner[-2] == '1')
    print('Owner spread correction and legacy snapshot compatibility passed.')
    assert 'SS1' not in state and 'SR1' in state
    send(bob, 'I 1 2112 0 1.54')
    quick = expect(alice, 'S', lambda row: 'SS1' in row and row[row.index('SS1')+1] == '2')
    assert quick[quick.index('SR1')+1:quick.index('SS1')] == ['2', '0', '0']
    print('Same-tick zoom and fire reached the observer while the bolt was cycling.')
    send(alice, 'I 2 8256 0 -1.54')
    held = expect(alice, 'G4', lambda row: row[5] == '3')
    assert 0 <= int(held[6]) < 3
    send(alice, 'I 3 8192 0 -1.54')
    launch = expect(alice, 'G4E', lambda row: row[2] == '0')
    flight = expect(alice, 'G4')
    assert flight[1] == launch[1] and flight[5:7] == ['4', '9']
    assert flight[11:14] == ['1', launch[3], '0']
    blast = expect(alice, 'G4E', lambda row: row[2] == '2')
    assert int(blast[1]) - int(launch[1]) == 121
    cleared = expect(alice, 'G4')
    assert cleared[1] == blast[1] and cleared[11] == '0'
    print('G400 hand timing, launch, fuse and projectile removal passed.')
    for peer in (bob, alice):
        send(peer, 'CQ_LeaveRoom')
        expect(peer, 'SA_LeaveRoom')
    send(alice, 'CQ_ListRooms')
    assert name not in expect(alice, 'SA_ListRooms')
print('TLS, room discovery, two-player match, firing and cleanup passed.')
