"""Exercise the verified TLS path and an actual match on a private loopback server."""
import asyncio
from contextlib import redirect_stderr
import io
from pathlib import Path
import ssl
import subprocess
import sys
import tempfile
import tomllib

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import play


async def test():
    with tempfile.TemporaryDirectory() as tmp:
        original, play.BUILD = play.BUILD, Path(tmp)
        cfg = play.BUILD / "master.cfg"
        cfg.write_text("ip=127.0.0.1\nport=7443\ntls_name=localhost\nname=Friend\nroom=Trial\n")
        a = play.arguments(["--name", "Alex"])
        assert (a.name, a.connect, a.port, a.tls_name) == ("Alex", "127.0.0.1", 7443, "localhost")
        b = play.arguments(["--connect", "10.1.2.3"])
        assert not b.tls_name and b.port is None and b.room != "Trial"
        assert not play.arguments(["--local"]).connect
        for invalid in ("port=0", "port=65536", "ip=abc.fly.dev", "ip=a\nip=b", "tls_name=x", "room=two words"):
            cfg.write_text(invalid)
            try:
                play.master(cfg)
                raise AssertionError(invalid)
            except ValueError:
                pass
        play.BUILD = original
    # A throwaway certificate and local TLS listener stand in for the Fly proxy.
    with tempfile.TemporaryDirectory() as directory:
        crt, key = (Path(directory) / f for f in ('cert.pem', 'key.pem'))
        subprocess.run(['openssl', 'req', '-x509', '-nodes', '-newkey', 'rsa:2048', '-days', '1',
                        '-subj', '/CN=localhost', '-addext', 'subjectAltName=DNS:localhost',
                        '-keyout', str(key), '-out', str(crt)], check=True, stderr=subprocess.PIPE)
        service = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        service.load_cert_chain(crt, key)
        client = ssl.create_default_context(cafile=str(crt))

    async with play.host_game(None, False, 2, 120) as game:
        async def edge(reader, writer):
            server, output = await asyncio.open_connection('127.0.0.1', game)
            try:
                for prefix in [b'W ', b'SA_CreateRoom ', b'SA_JoinRoom ', b'SN_StartBattle ',
                               b'SA_ReadyBattleSuccess ']:
                    request = await reader.readline()
                    output.write(request)
                    await output.drain()
                    while reply := await server.readline():
                        writer.write(reply)
                        await writer.drain()
                        if reply.startswith(prefix):
                            break
                writer.write(await server.readline())
                await writer.drain()
                await reader.read()
            finally:
                output.close()
                writer.close()

        async with await asyncio.start_server(edge, '127.0.0.1', 0, ssl=service) as proxy:
            port = proxy.sockets[0].getsockname()[1]
            async with play.tls_relay('127.0.0.1', port, client, server_name='localhost') as local:
                for _ in range(2):
                    reader, writer = await asyncio.open_connection('127.0.0.1', local)

                    async def exchange(line, prefix):
                        if line:
                            writer.write(line+b'\n')
                            await writer.drain()
                        while reply := await reader.readline():
                            if reply.startswith(prefix):
                                return reply.split()
                        raise AssertionError(f'Connection lost at {prefix}')

                    uid = (await exchange(b'SA2R4 Native', b'W '))[1]
                    created = await exchange(b'CQ_CreateRoom Trial 2 7', b'SA_CreateRoom ')
                    assert created[3] == b'2'
                    joined = await exchange(b'CQ_JoinRoom '+created[1], b'SA_JoinRoom ')
                    assert joined[3] == uid
                    start = await exchange(b'CQ_StartBattle', b'SN_StartBattle ')
                    assert start[4] == b'Final_CrossCounter_P' and start[6] == b'120'
                    await exchange(b'CQ_ReadyBattleSuccess '+start[2], b'SA_ReadyBattleSuccess ')
                    state = await exchange(b'', b'S ')
                    assert state[8:10] == [b'1', b'Native'] and state[32] == b'7', state
                    writer.close()
                    await writer.wait_closed()
                    await asyncio.sleep(.2)
            error = io.StringIO()
            with redirect_stderr(error):
                async with play.tls_relay('127.0.0.1', port, client) as local:
                    reader, writer = await asyncio.open_connection('127.0.0.1', local)
                    assert not await reader.read(1)
                    writer.close()
            assert 'CERTIFICATE_VERIFY_FAILED' in error.getvalue(), error.getvalue()
    config = tomllib.loads((play.ROOT/'fly.toml').read_text())
    service = config['services'][0]
    assert service['internal_port'] == 7450
    assert service['ports'] == [{'port':7443, 'handlers':['tls']}]
    print('TLS relay, verified hostname, reconnect, map, character and local server lifecycle passed')


asyncio.run(asyncio.wait_for(test(), 15))
