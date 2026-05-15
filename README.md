# ESP32 Claude/Codex Usage Monitor

Desk display for Claude and Codex usage windows on an ESP32-2432S028R/CYD with
a 320x240 ILI9341 TFT.

The device polls Claude and Codex usage endpoints directly over WiFi. Claude
uses cookies plus org UUID. Codex uses cookies plus a short-lived bearer token
that is refreshed on the host and pushed over USB serial.

## Hardware

- ESP32-2432S028R / Cheap Yellow Display
- ILI9341 TFT, 320x240 landscape
- USB serial adapter exposed as `/dev/ttyUSB0` in the VM

Opening the serial port resets this board because of the auto-reset wiring.
The firmware is designed to tolerate that and waits briefly for serial refresh
commands during boot.

## Host Setup

Install/use PlatformIO and the Python venv under `tools/.venv`.

Keep Firefox logged into:

- `claude.ai`
- `chatgpt.com`

Create `firmware/wifi.local.txt`:

```text
YourSSID
YourPassword
```

Generate `firmware/secrets.h`:

```bash
tools/.venv/bin/python tools/build_secrets.py
```

`firmware/secrets.h` and `firmware/wifi.local.txt` are ignored and must not be
committed.

## Build And Flash

```bash
cd firmware
pio test -e native
pio run
pio run -t upload
```

If the captive portal HTML changed:

```bash
pio run -t uploadfs
```

If storage is corrupted from older builds:

```bash
pio run -t erase
pio run -t upload
pio run -t uploadfs
```

## First Boot

With `firmware/secrets.h` present, the device seeds WiFi and initial credentials
on boot. Without secrets, long-press BOOT or boot without WiFi credentials to
enter the captive portal.

The portal can set:

- WiFi SSID/password
- Claude cookie header
- Claude org UUID
- Codex cookie header
- Codex bearer

For routine use, prefer USB serial refresh for Codex.

## USB Serial Refresh

Full refresh:

```bash
cd /home/kali/dev/esp32_usage_monitor
tools/.venv/bin/python tools/push_serial.py --port /dev/ttyUSB0
```

Bearer-only refresh:

```bash
tools/.venv/bin/python tools/push_serial.py --port /dev/ttyUSB0 --bearer-only
```

Expected final acknowledgement:

```text
@usage:ok codex_cookie=... codex_bearer=... claude_cookie=... claude_org=36
```

For cron:

```cron
*/45 * * * * cd /home/kali/dev/esp32_usage_monitor && tools/.venv/bin/python tools/push_serial.py --port /dev/ttyUSB0 --bearer-only >> /tmp/esp32_usage_serial_refresh.log 2>&1
15 4 * * * cd /home/kali/dev/esp32_usage_monitor && tools/.venv/bin/python tools/push_serial.py --port /dev/ttyUSB0 >> /tmp/esp32_usage_serial_refresh.log 2>&1
```

## Storage Model

Large credentials are stored in SPIFFS:

- `/c_cookie.txt`
- `/x_cookie.txt`
- `/x_bearer.txt`

NVS stores small settings:

- WiFi SSID/password
- Claude org UUID

This avoids NVS fragmentation and `NOT_ENOUGH_SPACE` failures when pushing
large cookies.

## Controls

- Short BOOT press: cycle Summary, Claude detail, Codex detail, Diagnostics
- Long BOOT press: enter config portal

## Troubleshooting

Codex stale auth:

```bash
tools/.venv/bin/python tools/push_serial.py --port /dev/ttyUSB0
```

Serial refresh reports short credential lengths:

- Flash the latest firmware.
- Run full refresh again.
- If still wrong, erase and reflash.

USB serial missing in the VM:

- Reattach USB device to the VM.
- Check with `find /dev -maxdepth 1 -name 'ttyUSB*' -o -name 'ttyACM*'`.

Display colors look wrong:

- Flash the latest build. The temporary 8-bit sprite renderer was removed.

Network VLAN cannot reach device:

- This is expected. Routine credential refresh is USB serial only.
