# Server on Debian behind a Cloudflare Tunnel

This guide sets up the Dormick server on a Debian computer at home, without
opening any ports on the router, so that clients connect to an address like
`dormick.example.com`.

## Can one address serve both the web and the desktop app?

Yes, and that is exactly how it works. The Cloudflare Tunnel sends all
traffic for `dormick.example.com` to one local port (3000). The Dormick server
on that port looks at the path itself:

```
https://dormick.example.com/          -> web app (browser)
wss://dormick.example.com/ws          -> WebSocket (desktop client)
https://dormick.example.com/health    -> server status
```

In the desktop client you type only `dormick.example.com`. The client adds
`wss://` and `/ws` by itself.

If a web version of the client is made one day, it would use **the same**
`/ws` and the same binary protocol (in JavaScript with `ArrayBuffer`/`DataView`,
and Opus through the WebCodecs API). The server would not need to change.

## The data path

```
Client ---TLS---> Cloudflare (nearest data center) <---tunnel (outgoing connection)--- cloudflared on Debian
                                                                                            |
                                                                              http://127.0.0.1:3000
                                                                                            |
                                                                                    dormick_server
```

`cloudflared` on your server **opens an outgoing connection** to Cloudflare by
itself. That is why no open port on the router is needed, and the ISP's block
on port forwarding does not matter. The Dormick server listens only on
`127.0.0.1`, so nobody on the network can reach it directly, around the
tunnel.

## 1. Server: download or build

### 1a. Easiest: the prebuilt server from the Release

The Linux package on the Releases page contains `dormick_server` (with no
extra libraries needed), `channels.txt`, `dormick.service` and the web page:

```bash
curl -LO https://github.com/hodzicmirza/dormick/releases/latest/download/dormick-linux-x86_64.tar.gz
tar xzf dormick-linux-x86_64.tar.gz
cd dormick-linux-x86_64
./dormick_server --help
```

Then go to step 2. The files are the same, only without `build/` and
`deploy/` in front of the names (for example
`sudo cp dormick_server channels.txt /opt/dormick/`).

### 1b. Or build from source

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build git pkg-config libssl-dev libopus-dev
git clone https://github.com/hodzicmirza/dormick.git
cd dormick
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDORMICK_BUILD_CLIENT=OFF
cmake --build build
ctest --test-dir build --output-on-failure
```

`-DDORMICK_BUILD_CLIENT=OFF` skips the GUI (a server does not need it). The
tests still use the client core, so `libssl-dev` and `libopus-dev` are needed.
If you do not need the tests either, add `-DDORMICK_BUILD_TESTS=OFF`.

Quick check:

```bash
./build/dormick_server --help
./build/dormick_server          # Ctrl+C to stop
```

## 2. Install as a service

```bash
# a user that cannot log in, only for the server
sudo useradd --system --no-create-home --shell /usr/sbin/nologin dormick

sudo mkdir -p /opt/dormick/web
sudo cp build/dormick_server /opt/dormick/
sudo cp deploy/channels.txt /opt/dormick/
sudo cp web/index.html /opt/dormick/web/
sudo chown -R root:dormick /opt/dormick
sudo chmod 750 /opt/dormick
sudo chmod 640 /opt/dormick/channels.txt   # channel passwords: only dormick can read

sudo cp deploy/dormick.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now dormick
```

Check:

```bash
systemctl status dormick
journalctl -u dormick -f          # live log (logins, channel joins)
curl http://127.0.0.1:3000/health
```

The service (`deploy/dormick.service`) runs the server as the user `dormick`,
with no write access to the disk and no access to `/home`. If the server
crashes, systemd starts it again after 3 seconds.

### Server options

| Option | Default | Description |
|---|---|---|
| `--port N` | 3000 | port |
| `--bind ADDRESS` | 127.0.0.1 | `127.0.0.1` = local only (for the tunnel); `0.0.0.0` = also from the LAN |
| `--channels FILE` | 3 built-in channels | list of channels, format in `deploy/channels.txt` |
| `--web FOLDER` | built-in web app | folder with your own `index.html` (the web app is already built into the server, so this is optional) |
| `--name NAME` | Dormick | name the clients see |
| `--max N` | 64 | most users at once |
| `--timeout S` | 30 | close a connection that sends nothing for S seconds (the client pings every 2 s) |
| `--max-per-ip N` | 5 | most connections from one address (behind the tunnel the address comes from `CF-Connecting-IP`) |
| `--quiet` | | no log in the console |
| `--help` | | list of options |

### Channels

`/opt/dormick/channels.txt`, one line per channel:

```
# id | name | password | max_users
1 | General  |         | 20
2 | Gaming   |         | 10
4 | Meeting  | secret  | 5
```

After a change: `sudo systemctl restart dormick`. If the file has an error,
the server does not start and the log says exactly which line is wrong, for
example `line 3: id 2 is used twice`.

## 3. Cloudflare Tunnel

Assumption: the domain (`example.com`) is already on Cloudflare (its DNS goes
through Cloudflare).

**If you already have a tunnel** (for another service), you do not need a new
one. Skip to 3c, add one more `hostname` to the `ingress` list of your
existing config, and route the new subdomain to the same tunnel:

```bash
cloudflared tunnel route dns <your-tunnel-name> dormick.example.com
sudo systemctl restart cloudflared
```

If the tunnel is managed from the Cloudflare dashboard (Zero Trust ->
Networks -> Tunnels, a "remotely managed" tunnel with a token), add a
**Public Hostname** there instead: subdomain `dormick`, your domain, service
type `HTTP`, URL `127.0.0.1:3000`. No file on the server changes.

### 3a. Install cloudflared

Follow Cloudflare's instructions for Debian (their apt repository), or
download the `.deb` package from GitHub (`cloudflare/cloudflared`, Releases)
and install it with `sudo dpkg -i`.

### 3b. Log in and create a tunnel

```bash
cloudflared tunnel login                 # open the link in a browser and pick the domain
cloudflared tunnel create dormick        # prints the tunnel ID and creates ~/.cloudflared/<ID>.json
cloudflared tunnel route dns dormick dormick.example.com
```

The last command creates a DNS record (CNAME) that points the subdomain to
the tunnel.

### 3c. Configuration

Copy `deploy/cloudflared-config.yml` to `/etc/cloudflared/config.yml`,
replace `TUNNEL_ID` and `dormick.example.com`, and move
`~/.cloudflared/<ID>.json` to `/etc/cloudflared/`. The core of the config:

```yaml
tunnel: TUNNEL_ID
credentials-file: /etc/cloudflared/TUNNEL_ID.json
ingress:
  - hostname: dormick.example.com
    service: http://127.0.0.1:3000
  - service: http_status:404
```

The `http_status:404` line must stay **last**: Cloudflare checks the rules
from top to bottom.

WebSocket needs no special option: Cloudflare recognizes it by the
`Upgrade: websocket` header and lets it through.

### 3d. Run the tunnel as a service

```bash
sudo cloudflared service install
sudo systemctl enable --now cloudflared
journalctl -u cloudflared -f
```

### 3e. Check from outside

From any other computer (or a phone on mobile data):

1. Open `https://dormick.example.com/` in a browser. It should say
   "online (... users, ... channels)". Type a nickname and click **Connect**:
   that is the web app, and it should show the channels.
2. `https://dormick.example.com/health` returns JSON, for example
   `{"status":"ok","users":3,"channels":5,"protocol":2}`.
3. The console bot:

   ```bash
   ./build/dormick_bot --server dormick.example.com --name Test --channel 1 --tone --duration 20
   ```

   It should print "Logged in to ...", "You joined ..." and every 5 s
   statistics with its own ping and the ping of the others in the channel.
   If another user is in channel 1, they will hear a 440 Hz tone.

## 4. Updating the server

```bash
curl -LO https://github.com/hodzicmirza/dormick/releases/latest/download/dormick-linux-x86_64.tar.gz
tar xzf dormick-linux-x86_64.tar.gz
sudo cp dormick-linux-x86_64/dormick_server /opt/dormick/
sudo cp dormick-linux-x86_64/web/index.html /opt/dormick/web/
sudo systemctl restart dormick
```

`channels.txt` is not overwritten, so your channels stay.

## 5. Security

### What the server does by itself

| Attack | Protection |
|---|---|
| Reaching the server around the tunnel | it listens only on `127.0.0.1`; the router has no open ports |
| Malformed or huge messages | every message is checked to the last byte, at most 4 KB, otherwise the connection is closed |
| Flooding with messages | token buckets per connection for audio, chat and commands |
| Filling the server with connections | at most `--max-per-ip` (5) connections per address, `--max` (64) in total, and a connection that does not log in within 10 s is closed even if it pings |
| Guessing a channel password | constant-time comparison; after 5 wrong passwords the connection is closed |
| Faking the client address | `CF-Connecting-IP` is trusted only for connections from `127.0.0.1` (cloudflared) |
| Reading files through the web page | only plain names from the web folder (no `/`, `..` or hidden files); Crow's own `static/` folder is turned off |
| Clickjacking, content sniffing | `Content-Security-Policy`, `X-Frame-Options: DENY`, `X-Content-Type-Options: nosniff`, `Referrer-Policy` |
| Other sites using the microphone through the web app | `Permissions-Policy: microphone=(self)`; the page cannot be put in a frame |
| Chat or names used to inject HTML into the web app | the web app only ever puts them in the page as text, never as HTML |
| A bug in the server | systemd sandbox: its own user, read-only system, no capabilities, a system call filter, `MemoryMax=512M`, `TasksMax=128` |

Check the sandbox and the open ports on the server:

```bash
systemd-analyze security dormick      # should say about 1.3 "OK"
sudo ss -ltnp | grep 3000             # must show 127.0.0.1:3000, not 0.0.0.0
```

### Recommended Cloudflare settings

In the Cloudflare dashboard, for your domain:

- **SSL/TLS -> Edge Certificates:** turn on *Always Use HTTPS* and set the
  *Minimum TLS Version* to 1.2.
- **Security -> WAF -> Rate limiting rules:** one rule, for example "URI Path
  equals `/ws`, more than 20 requests in 10 seconds from the same IP -> Block
  for 1 minute". A normal client opens `/ws` once per connection.
- **Do not** turn on *Bot Fight Mode*, *Under Attack Mode* or a *Managed
  Challenge* for this hostname: the desktop app is not a browser and cannot
  solve a challenge, so it would not be able to connect.

### The Debian machine itself

- Keep it updated: `sudo apt install unattended-upgrades` installs security
  updates automatically.
- Do not forward any port to it (the tunnel does not need one). If you use
  SSH, allow only keys (`PasswordAuthentication no` in
  `/etc/ssh/sshd_config`).
- Update Dormick when a new release comes out (section 4).

## 6. Troubleshooting

| Symptom | Cause and fix |
|---|---|
| The page works, the client says "Connection lost: ... 404" | The client does not go to `/ws`. Type only the domain, with no path. |
| The client says "certificate verify failed" | The clock on the client is wrong, or an antivirus intercepts TLS. |
| `502 Bad Gateway` from Cloudflare | `dormick_server` is not running or does not listen on the port from `config.yml`. `systemctl status dormick`. |
| The connection drops after exactly ~100 s | Old client version without WebSocket ping. The new one pings every 20 s. |
| The server does not start: "port in use" | Something else already listens on 3000 (for example the old Node.js server from `legacy/`). `sudo ss -ltnp \| grep 3000`. |
| Choppy voice | Help -> Voice statistics: if "Underruns" keeps growing, the network is unstable (Wi-Fi, home upload). The server's upload must handle ~60 kbit/s × number of listeners per speaker. |
| "That name is already taken", but nobody is connected | The client lost the internet without logging out cleanly, so the server is still waiting. After 30 s without a ping the server removes it (`--timeout`). |

## 7. Alternatives (if UDP is ever needed)

The Cloudflare Tunnel is the simplest option and free, but it does not pass
UDP. If even lower latency were needed:

- **Check IPv6.** Many ISPs that block IPv4 ports (CGNAT) give a public IPv6
  address. Then no port forwarding is needed at all, only a firewall rule.
- **A small VPS as a relay.** A VPS for a few euros a month with a public IP
  address, connected to the home server with WireGuard. The VPS forwards a UDP
  port to the home server.

Both would need another transport in the protocol (for example UDP for audio,
WebSocket for everything else). The `Audio` and `AudioOut` messages are
already small and self-contained, so for UDP you would only need to add a
session identifier (so the server knows who a datagram is from), which the
client would get in the `Welcome` message over the WebSocket.
