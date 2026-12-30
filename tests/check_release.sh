#!/usr/bin/env bash
# Verify the running release before sending test traffic to the public endpoint.
set -euo pipefail
: "${FLY_APP:?Set FLY_APP to the bare app name}"
tag=${1:?Pass the expected image tag}
cd "$(dirname "$0")/.."

for attempt in {1..12}; do
    if flyctl status --app "$FLY_APP" --json | jq -e --arg tag "$tag" '
        .Machines | length == 1 and
        (.[0] | .state == "started" and .image_ref.tag == $tag and
            (.checks | any(.name == "servicecheck-00-tcp-7450") and
                       all(.status == "passing")))' >/dev/null; then
        echo "Running $tag on one healthy Fly Machine."
        exec timeout 60 python3 tests/live_master.py --hostname "$FLY_APP.fly.dev"
    fi
    echo "Waiting for $tag and healthy TCP checks ($attempt/12)"
    sleep 5
done
echo "Running image or health checks did not match $tag" >&2
flyctl status --app "$FLY_APP"
flyctl checks list --app "$FLY_APP"
exit 1
