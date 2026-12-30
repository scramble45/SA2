#!/usr/bin/env bash
# Real Home screen, local master and an independent lobby subscriber.
set -euo pipefail
if [[ ${1-} != --inside-xvfb ]]; then
    exec xvfb-run -a -s '-screen 0 1440x900x24' bash "$0" --inside-xvfb
fi
root=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$root/work"
run=$(mktemp -d "$root/work/lobby-chat.XXXXXX")
echo "Lobby screenshots and logs in $run"
ln -s "$(cd "${SA2_TEST_DATA:-$root/build}" && pwd)/assets" "$run/assets"
cd "$run"
unset SA2_ROOM
export SA2_SETTINGS="$run/settings.ini" SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1
port=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])')
"$root/build/sa2-server" --bind 127.0.0.1 --fill 0 --port "$port" >server.log 2>&1 &
server=$!
trap 'kill "$server" 2>/dev/null || true' EXIT
for _ in {1..200}; do
    grep -q 'listening' server.log && break
    kill -0 "$server"
    sleep .05
done
grep -q 'listening' server.log
"$root/build/sa2-client" --host 127.0.0.1 --port "$port" --name Mika --width 1280 --height 720 >client.log 2>&1 &
game=$!
trap 'kill "$game" "$server" 2>/dev/null || true' EXIT
id=$(timeout 45 xdotool search --sync --onlyvisible --name 'Sudden Attack 2   /   Lobby')
xdotool windowfocus "$id"
python3 - "$port" "$id" <<'PY'
import socket
import subprocess
import sys
import time
from PIL import Image

port, window = sys.argv[1:]


def key(name):
    subprocess.run(['xdotool', 'key', name], check=True)


def compose(text):
    key('Return')
    # SDL must start text input in response to Return before the first character.
    capture('compose', lambda im: pixels(im, (60, 690, 320, 693), gold) > 150)
    subprocess.run(['xdotool', 'type', '--delay', '25', text], check=True)


def capture(stage, check):
    # At 1280x720 the 24-unit history rows occupy 16 pixels each.
    # Only text can be this bright on top of the shaded chat panel.
    name = stage + '.png'
    deadline = time.monotonic() + 6
    while True:
        subprocess.run(['magick', 'import', '-window', window, name], check=True)
        with Image.open(name) as raw:
            image = raw.convert('RGB')
        assert image.size == (1280, 720), image.size
        if check(image):
            return
        if time.monotonic() > deadline:
            raise AssertionError('Unexpected lobby display in ' + name)
        time.sleep(.1)


def pixels(image, area, test):
    x1, y1, x2, y2 = area
    rgb = image.load()
    return sum(test(*rgb[x, y]) for x in range(x1, x2) for y in range(y1, y2))


def white(r, g, b):
    return min(r, g, b) > 165


def gold(r, g, b):
    return r > 170 and g > 120 and b < 100


with socket.create_connection(('127.0.0.1', int(port)), timeout=6) as observer, observer.makefile('rb') as lines:
    observer.sendall(b'SA2R4 Rio\n')
    assert b'LC1' in lines.readline().split()
    for _ in range(150):
        observer.sendall(b'CQ_Lobby\n')
        if lines.readline() == b'SA_Lobby 2\n':
            break
        time.sleep(.1)
    else:
        raise AssertionError('Native client never subscribed to the lobby')

    draft = (130, 695, 320, 718)
    sent = (65, 543, 320, 559)
    reply = (65, 559, 320, 575)
    compose('discard this draft')
    capture('draft', lambda im: pixels(im, draft, white) > 30)
    key('Escape')
    capture('cancelled', lambda im: pixels(im, draft, white) < 15)
    observer.sendall(b'CQ_Lobby\n')
    assert lines.readline() == b'SA_Lobby 2\n', 'Escape sent a draft or left the lobby'

    compose('meet in mansion')
    key('Return')
    # An accidentally sent or retained draft would also fail this exact match.
    received = lines.readline()
    assert received == b'SN_LobbyChat Mika meet in mansion\n', received
    capture('sent', lambda im: pixels(im, sent, gold) > 30 and pixels(im, reply, white) == 0)

    observer.sendall(b'CQ_LobbyChat see you by the pool\n')
    assert lines.readline() == b'SN_LobbyChat Rio see you by the pool\n'
    capture('received', lambda im: pixels(im, sent, gold) > 30 and pixels(im, reply, white) > 30)
    print('Lobby compose, cancellation, attributed delivery, echo and incoming reply passed')
PY
# Let SDL release the window before xvfb-run closes the display.
xdotool key Escape Return
for _ in {1..100}; do
    if ! kill -0 "$game" 2>/dev/null; then
        wait "$game"
        exit 0
    fi
    sleep .05
done
echo 'Client did not leave Home normally' >&2
exit 1
