# ESP32 Claude/Codex Usage Monitor

Desk display for Claude and Codex usage windows on an ESP32-2432S028R/CYD with
a 320x240 ILI9341 TFT.

The ESP32 polls the Claude and Codex usage endpoints over WiFi. Claude uses a
browser cookie header plus a Claude organization UUID. Codex uses a browser
cookie header plus a short-lived bearer token. The host refreshes those values
from Firefox and pushes them to the ESP32 over USB serial.

## Hardware

- ESP32-2432S028R / Cheap Yellow Display
- 320x240 ILI9341 TFT
- USB data cable connected to the ESP32 serial port

The firmware defaults to `/dev/ttyUSB0`. Override that with `--port` or the
`ESP32_PORT` environment variable if your board appears somewhere else, such as
`/dev/ttyACM0`.

Opening the serial port may reset some ESP32 boards because of auto-reset
wiring. The firmware waits briefly during boot so serial credential refresh can
still complete after that reset.

## Host Setup

From the repo root:

```bash
python3 -m venv tools/.venv
tools/.venv/bin/python -m pip install -r tools/requirements.txt
```

Keep Firefox logged into both services on the same host that runs the refresh
scripts:

- `https://claude.ai`
- `https://chatgpt.com`

The scripts read Firefox cookies with `browser-cookie3`, then use `curl_cffi` to
discover the Claude org UUID and Codex bearer token.

## Create Local Secrets

Create `firmware/wifi.local.txt` with exactly two non-empty lines:

```text
YourWiFiSSID
YourWiFiPassword
```

Generate `firmware/secrets.h`:

```bash
tools/.venv/bin/python tools/build_secrets.py
```

Expected output includes the WiFi SSID, Claude cookie count, Claude org UUID,
Codex cookie count, and whether a Codex bearer was found.

`firmware/secrets.h` contains live credentials. `firmware/secrets.h` and
`firmware/wifi.local.txt` are gitignored and must not be committed.

## Flash Workflow

Build secrets, run native tests, build firmware, upload firmware, and upload the
SPIFFS filesystem:

```bash
./flash.sh
```

Use a different serial port:

```bash
./flash.sh --port /dev/ttyACM0
```

Upload only the SPIFFS filesystem, useful after changing `firmware/data`:

```bash
./flash.sh --fs-only
```

Erase flash before uploading, useful when moving from older NVS-based builds:

```bash
./flash.sh --erase
```

Skip tests during a quick local flash:

```bash
./flash.sh --no-test
```

## First Boot

If `firmware/secrets.h` exists, the device seeds WiFi and initial credentials on
boot. After WiFi connects, both panels should populate once the first sync
finishes.

Without `firmware/secrets.h`, or if WiFi is not configured, use the captive
portal. Long-press BOOT to enter portal mode. The portal can set:

- WiFi SSID/password
- Claude cookie header
- Claude org UUID
- Codex cookie header
- Codex bearer

For normal use, prefer USB serial refresh instead of editing portal fields.

## Refresh Credentials

Full refresh:

```bash
./refresh_creds.sh
```

Bearer-only refresh, useful for the short-lived Codex token:

```bash
./refresh_creds.sh --bearer-only
```

Use a different serial port:

```bash
./refresh_creds.sh --port /dev/ttyACM0
```

Expected final acknowledgement:

```text
@usage:ok codex_cookie=... codex_bearer=... claude_cookie=... claude_org=36
```

## Cron Refresh

Use an absolute repo path in cron:

```cron
*/45 * * * * cd /path/to/esp32_usage_monitor && ./refresh_creds.sh --bearer-only >> /tmp/esp32_usage_serial_refresh.log 2>&1
15 4 * * * cd /path/to/esp32_usage_monitor && ./refresh_creds.sh >> /tmp/esp32_usage_serial_refresh.log 2>&1
```

The first job keeps the Codex bearer fresh. The second job periodically refreshes
the full cookie set.

## Storage Model

Large credentials are stored in SPIFFS:

- `/c_cookie.txt`
- `/x_cookie.txt`
- `/x_bearer.txt`

NVS stores small settings:

- WiFi SSID/password
- Claude org UUID

This avoids NVS fragmentation and `NOT_ENOUGH_SPACE` failures when pushing large
cookies.

## Controls

- Short BOOT press: cycle Summary, Claude detail, Codex detail, Diagnostics
- Long BOOT press: enter config portal

## Troubleshooting

Codex stale auth or missing Codex usage:

```bash
./refresh_creds.sh
```

Serial refresh reports short credential lengths:

- Confirm Firefox is logged into `claude.ai` and `chatgpt.com`.
- Run `tools/.venv/bin/python tools/build_secrets.py`.
- Run `./refresh_creds.sh`.
- If the device was flashed from an older build, run `./flash.sh --erase`.

USB serial device missing:

```bash
find /dev -maxdepth 1 -name 'ttyUSB*' -o -name 'ttyACM*'
```

If the ESP32 is on a different VLAN than the host, no LAN access is required for
credential refresh. Routine refresh uses USB serial only.
