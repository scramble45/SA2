"""Black-box test of the replacement protocol and actual Warehouse server."""
from contextlib import ExitStack
from pathlib import Path
import socket
import subprocess
import time
import sys

build = Path(__file__).resolve().parents[1] / 'build'
with socket.socket() as reservation:
    reservation.bind(('127.0.0.1', 0))
    address = reservation.getsockname()
with ExitStack() as stack:
    server = subprocess.Popen([str(build / ('sa2-server.exe' if sys.platform == 'win32' else 'sa2-server')),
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
        sock.sendall(f'SA2R1 {room} {name}\n'.encode())
        assert stream.readline().startswith(b'W ')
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
