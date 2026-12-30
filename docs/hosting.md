# Hosting the SA2 friends server on Fly.io

Extract the server-only tarball into its own folder and run these commands there. Install flyctl and sign in with your Fly.io account. Choose a unique app name, set the primary region near your group in `fly.toml`, and replace both placeholders. The room code accepts 1–40 letters, digits, underscores or hyphens.

```sh
fly apps create YOUR_APP
fly secrets set SA2_ROOM=YOUR_PRIVATE_CODE --stage -a YOUR_APP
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

Players can set the IP or app hostname in their private `build/master.cfg` with `port=7443` and `tls_name=YOUR_APP.fly.dev`. The command below uses the app name even with a dedicated IP. The launcher verifies the TLS certificate for YOUR_APP.fly.dev. Port 7450 is internal plain TCP. From the game directory on two clients, run the launcher with different names and the same code.

```sh
./play.sh --fly YOUR_APP --name Alex --room YOUR_PRIVATE_CODE
```

Use `play.cmd` in Windows. Choose the same map or use Find Room. Check `fly checks list -a YOUR_APP` and `fly logs -a YOUR_APP` if either client cannot connect. A TCP check confirms a listener. Joining a room and seeing a second player confirms the game protocol.

Room lookup is by code. This host has no account database, global public server directory or persistent player progression.
