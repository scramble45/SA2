"""Exercise a client from the extracted release against disposable listeners."""
from pathlib import Path
import socket
import ssl
import subprocess
import sys
import tempfile


def check(command, directory, tls):
    # The client is launched directly, outside the build directory, like a shortcut.
    config = Path('master.cfg')
    log = Path('sa2-client.log')
    log.unlink(missing_ok=True)
    with socket.socket() as server:
        server.bind(('127.0.0.1', 0))
        server.listen()
        server.settimeout(40)
        port = server.getsockname()[1]
        config.write_text(f'ip=127.0.0.1\nport={port}\nname=PackTest\n'
                          + ('tls_name=localhost\n' if tls else ''))
        with subprocess.Popen([*command, '--check-server'], cwd=directory) as game:
            peer, _ = server.accept()
            with peer:
                peer.settimeout(10)
                if tls:
                    try:
                        with tls.wrap_socket(peer, server_side=True):
                            raise AssertionError('Client accepted an untrusted certificate')
                    except (ssl.SSLError, ConnectionResetError):
                        pass
                else:
                    with peer.makefile('rb') as reader:
                        assert reader.readline() == b'SA2R4 PackTest\n'
                        assert reader.readline() == b'CQ_ListRooms\n'
                        peer.sendall(b'W 1\nSA_ListRooms 0\n')
            rc = game.wait(timeout=40)
    config.unlink()
    if tls:
        assert rc != 0 and 'certificate check failed' in log.read_text(), rc
    else:
        assert rc == 0 and 'SA2R4 directory OK' in log.read_text(), rc


if __name__ == '__main__':
    assert Path.cwd().name == 'build' and not Path('master.cfg').exists()
    with tempfile.TemporaryDirectory() as tmp:
        cert, key = Path(tmp)/'crt.pem', Path(tmp)/'key.pem'
        subprocess.run(['openssl', 'req', '-x509', '-nodes', '-newkey', 'rsa:2048',
                        '-days', '1', '-subj', '/CN=localhost', '-addext',
                        'subjectAltName=DNS:localhost', '-keyout', key, '-out', cert],
                       check=True, stderr=subprocess.PIPE)
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(cert, key)
        check(sys.argv[1:], tmp, None)
        check(sys.argv[1:], tmp, context)
        print('Direct launch, SA2R4 directory and untrusted certificate rejection passed')
