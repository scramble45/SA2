# Hosting the SA2 server on Fly.io

Extract the server-only tarball into its own folder and run these commands there. Install flyctl and sign in with your Fly.io account. Choose a unique app name, set the primary region near your group in `fly.toml`, and replace YOUR_APP with its name.

```sh
fly apps create YOUR_APP
fly config validate --strict -a YOUR_APP
fly deploy --ha=false -a YOUR_APP
fly status -a YOUR_APP
fly ips list -a YOUR_APP
```

The single machine holds the roster and matches in memory. A restart ends active matches. Do not distribute a room across several machines. The template keeps one machine running in the primary region to avoid a cold start. Set `min_machines_running = 0` before deploying if you prefer it to stop when idle. Compute and outbound traffic can incur charges.

## Dedicated inbound IPv4

Fly terminates TLS on TCP port 7443, so a shared IPv4 works with the launcher. A dedicated inbound IPv4 is useful for a unique address or firewall allowlist. Fly lists it at $2 per month in addition to other usage. See [public networking](https://fly.io/docs/networking/services/) and [pricing](https://fly.io/docs/about/pricing/).

If you want the dedicated address, run the following once, after creating the app. Omit this step to avoid allocating a paid address.

```sh
fly ips allocate-v4 -a YOUR_APP
fly ips list -a YOUR_APP
```

If both types are listed, identify the old **shared** IPv4 in the list and release only that address with `fly ips release OLD_SHARED_IPV4 -a YOUR_APP`. Keep the dedicated address and IPv6. If there is no IPv4 and you prefer a shared one, use `fly ips allocate-v4 --shared -a YOUR_APP`. The public IP belongs to the app. It is separate from any outbound egress IP.

## Join and verify

Players can set the IP or app hostname in their private `build/master.cfg` with `port=7443` and `tls_name=YOUR_APP.fly.dev`. The command below uses the app name even with a dedicated IP. The launcher verifies the TLS certificate for YOUR_APP.fly.dev. Port 7450 is internal plain TCP. From the game directory on two clients, run the launcher with different names.

```sh
./play.sh --fly YOUR_APP --name Alex
```

Use `play.cmd` in Windows. Open Normal Battle. Create a match on the first client, then select it from the room list on the second. Check `fly checks list -a YOUR_APP` and `fly logs -a YOUR_APP` if either client cannot connect. A TCP check confirms a listener. Joining a room and seeing a second player confirms the game protocol.

This host is both the master directory and the match simulation. There is no separate dedicated server to run per map. The public list shows active room names, maps, human and bot counts, scores and match state. Names are unauthenticated and progression is not persisted. Anyone who can connect can play.

A host that explicitly sets `SA2_ROOM` runs a private single room instead. In that mode, the directory is closed and players need the configured name to enter. Leave that variable unset for the public master. If it was set on a previous deployment, remove it with `fly secrets unset SA2_ROOM -a YOUR_APP` when ready to reopen the server. This restarts the app.

## Private app configuration

The repository tracks `fly.example.toml`. The `make package-server` command copies it to `fly.toml` if the local file is missing. To use the CLI without an app flag, add `app = "YOUR_APP"` at the top of your local `fly.toml`. Keep your app identity out of Git. GitHub Actions supplies the name through `FLY_APP`.

## Deploy from GitHub Actions

Skip the seed command if your app already has a `sa2-tables-v11` image in the registry. A new app needs its own seeded image. Fly marked Chicago (`ord`) deprecated during the first release, although the machine started there successfully. Check availability before creating another host.

The [workflow](../.github/workflows/deploy-fly.yml) compiles the checked-out server code on Ubuntu x86-64. It gets only the collision, cover, navigation, seven maps’ objective and skeletal hit tables from your app's private Fly registry. The original game, data archive, personal settings and compiled executables stay out of Git. GitHub needs no game download URL.

1. Create the Fly app once, choose a primary region in the repository's `fly.example.toml` and sign in locally. The following seed command can run from the extracted server-only bundle, even without Docker on your machine. It uses a remote Fly builder and pushes an image to the Fly registry. It does not start the server. Re-run it if the map data change or the tag is no longer available.
2. Create an app-scoped token. The example expires after 30 days. Store the entire printed value including the prefix in the GitHub secret below. Keep it out of the project and chat.

```sh
fly deploy --app YOUR_APP --remote-only --build-only --push --image-label sa2-tables-v11
fly tokens create deploy --app YOUR_APP --expiry 720h
```

3. Under **Settings → Secrets and variables → Actions → Variables**, add the repository variable `FLY_APP`. For a host called `example-game.fly.dev`, enter only `example-game` without quotes, spaces or a port. Under **Settings → Environments**, create **production**, restrict deployments to **main** and add `FLY_API_TOKEN` as an environment secret. Avoid duplicate names across scopes. See [GitHub's variable settings](https://docs.github.com/en/actions/how-tos/write-workflows/choose-what-workflows-do/use-variables).
4. Push a server or deployment change to **main**, or choose **Actions → Deploy SA2 server → Run workflow** on **main**. Both paths deploy automatically after testing the packaged executable. A release restarts the in-memory host and ends open matches. Changes to shared movement headers also deploy. Other client-only and documentation-only pushes skip deployment. Renew the token before it expires. App creation and paid IP allocation stay outside the workflow.
5. Check the run summary for the verified commit. The workflow tags the image with `git-` followed by the full commit SHA. It requires one started Machine on that tag with passing health checks, then connects two test players over TLS and verifies discovery, firing and room cleanup. A failed post-deploy check marks the job failed and leaves the release in place for inspection.

To repeat the release check on Linux with flyctl, jq and Python installed, run `FLY_APP=YOUR_APP bash tests/check_release.sh "git-$(git rev-parse HEAD)"` from the deployed revision. For the initial v11 seed deployment use `sa2-tables-v11` as the tag.

The seed uses the same Dockerfile and directory structure as a normal deployment. The workflow never executes the seed image. It copies out its tables and builds a fresh image using the tested server. Fly has no guaranteed retention period for unused registry tags. Keep your local server package as a backup.

See [Fly's GitHub Actions setup](https://fly.io/docs/launch/continuous-deployment-with-github-actions/), [app deploy tokens](https://fly.io/docs/flyctl/tokens-create-deploy/) and [Fly registry](https://fly.io/docs/blueprints/using-the-fly-docker-registry/).
