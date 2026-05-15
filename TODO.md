# TODO

Snapshot of where things stand and what remains.

## Current State

- ESP32-2432S028R (CYD), landscape 320x240 TFT.
- WiFi STA, NTP, and direct HTTPS polling are working.
- Claude pane is live.
- Codex pane is live when a fresh Codex bearer is present.
- Codex bearer refresh is handled by USB serial using `tools/push_serial.py`.
- Normal-mode LAN refresh endpoint was removed. The device no longer exposes a
  credential update endpoint on the WiFi VLAN.
- Large credentials are stored in SPIFFS files:
  - `/c_cookie.txt`
  - `/x_cookie.txt`
  - `/x_bearer.txt`
- NVS is used for small settings: WiFi, Claude org, and legacy fallback chunks.
- Native tests pass and the firmware builds.

## Why Codex Uses Host Refresh

`https://chatgpt.com/api/auth/session` returns a full response from the host via
`curl_cffi`, but the ESP32 HTTP stack truncates it. The firmware therefore does
not try to fetch Codex bearer tokens itself. The host refreshes browser cookies
and bearer token, then sends them over USB serial.

## Routine Commands

Build fresh host-side secrets:

```bash
tools/.venv/bin/python tools/build_secrets.py
```

Push credentials over USB serial:

```bash
tools/.venv/bin/python tools/push_serial.py --port /dev/ttyUSB0
```

Bearer-only refresh:

```bash
tools/.venv/bin/python tools/push_serial.py --port /dev/ttyUSB0 --bearer-only
```

Recommended cron:

```cron
*/45 * * * * cd /home/kali/dev/esp32_usage_monitor && tools/.venv/bin/python tools/push_serial.py --port /dev/ttyUSB0 --bearer-only >> /tmp/esp32_usage_serial_refresh.log 2>&1
15 4 * * * cd /home/kali/dev/esp32_usage_monitor && tools/.venv/bin/python tools/push_serial.py --port /dev/ttyUSB0 >> /tmp/esp32_usage_serial_refresh.log 2>&1
```

## Remaining V1 Work

- [x] Claude usage fetch and parse.
- [x] Codex usage fetch and parse.
- [x] Codex bearer-from-host path.
- [x] USB serial credential refresh.
- [x] Remove normal-mode LAN refresh endpoint.
- [x] Move large credential storage out of NVS and into SPIFFS.
- [x] Remove temporary Codex `[codex]` serial diagnostics.
- [x] UI polish pass and reduced Summary redraw flicker.
- [x] Write README.
- [x] Update endpoint/refresh docs.
- [ ] Final hardware verification:
  - Flash latest firmware.
  - Run `tools/push_serial.py`.
  - Confirm final line reports full credential lengths.
  - Confirm Claude and Codex panes are green.
  - Leave device running for 1 hour and watch for stale auth, heap drift, or UI corruption.
- [ ] Optional first-run validation:
  - Erase flash/NVS.
  - Reflash firmware and SPIFFS.
  - Test captive portal from a phone.
  - Push Codex bearer over serial after portal setup.

## Later Work

- TLS cert pinning (`net.cpp` currently uses `setInsecure()`).
- Local timezone instead of UTC.
- Touchscreen UX via XPT2046.
- OTA updates.
- Optional LVGL or more advanced partial-render UI if needed.

## Operational Notes

- Opening `/dev/ttyUSB0` resets this board in the VM. This is expected with the
  CH340/auto-reset wiring. Firmware waits briefly during boot for serial refresh.
- Keep Firefox logged into Claude and ChatGPT on the host. The refresh scripts
  read Firefox cookies.
- Do not commit `firmware/secrets.h` or `firmware/wifi.local.txt`.
