# ESP32 Claude/Codex Usage Monitor — Design

**Date:** 2026-05-13
**Status:** Draft, awaiting user review

## Goal

A standalone desk gadget that shows current Claude Code and OpenAI Codex
session-usage limits on a 240×320 ILI9341 TFT, updated every ~30 s. The device
holds its own session cookies and polls `claude.ai` and `chatgpt.com` directly
over WiFi; the host PC is only involved when re-pasting cookies after expiry.

## Non-goals

- No host-side daemon, proxy, or relay.
- No on-device login flow (no MFA, no OAuth dance).
- No historical graphs / time series — only the current window.
- No OTA updates in v1 — USB flashing only.
- No touchscreen UI; one physical button.

## Hardware

| Item | Choice | Notes |
|---|---|---|
| MCU | ESP32 or ESP32-S3 dev board | S3 preferred (more heap headroom for TLS); classic ESP32 works but is tight. |
| Display | ILI9341 240×320 SPI TFT | Driven by `TFT_eSPI`. Portrait orientation. |
| Input | BOOT button (GPIO0) | Cycles detail screens. |
| Power | USB-C / micro-USB from host or wall | Device draws < 250 mA. |
| Connectivity | 2.4 GHz WiFi STA | One stored SSID/PSK. |

Wiring is standard SPI; the firmware's `User_Setup.h` will pin out the
configured GPIOs. Final pin map captured at implementation time.

## Architecture

```
┌──────────────────────────┐         HTTPS
│ ESP32 + ILI9341          │  ───────────────────►  claude.ai
│                          │                        chatgpt.com
│  config web UI (AP mode) │  ◄──── you paste ────  (browser devtools)
│  cookie store (NVS)      │
│  TLS HTTPS client        │
│  JSON parser             │
│  UI / render loop        │
└──────────────────────────┘
```

Three internal modules with clear boundaries:

1. **`net`** — WiFi connection, HTTPS GET with cookie jar, `Set-Cookie`
   capture, Cloudflare challenge detection. Returns raw response bodies.
2. **`fetchers`** — One module per upstream (`claude_fetcher`,
   `codex_fetcher`). Knows the specific endpoint paths and shape-shifts the
   response into the shared `UsageSnapshot` struct.
3. **`ui`** — State machine + TFT rendering. Pure function of
   `UsageSnapshot` + `Status` + current screen index.

`fetchers` depend on `net`. `ui` depends on neither — it takes a snapshot and
renders. This boundary lets us unit-test the UI on host (PlatformIO
`test_native`) with fixture snapshots.

## Operating modes

The firmware boots into one of two modes based on NVS state:

### Config mode (AP)

Triggered when: no WiFi credentials stored, no cookies stored, or BOOT held
for 5 s at power-up.

The ESP32 brings up a SoftAP named `claude-monitor-XXXX` (last 4 of MAC) with
no password. Hitting any URL in a browser lands on a captive-portal page
served from the device. The page has:

- WiFi: SSID dropdown (from scan) + password field.
- Claude cookies: textarea, paste the entire `Cookie:` header value as
  copied from browser devtools → Network → any `claude.ai/api/...` request →
  right-click → Copy as cURL → extract `-H 'cookie: ...'`. Or paste the
  cookies as `name=value; name=value; ...`.
- Claude org UUID: text field. Captured from the same devtools view — most
  Claude API URLs are `/api/organizations/<uuid>/...`. If omitted, the device
  calls `/api/bootstrap` on first sync to discover it.
- Codex cookies: same textarea pattern for `chatgpt.com`.

Submitting writes WiFi creds + cookie blobs + org UUID to NVS and reboots
into normal mode.

### Normal mode (STA)

1. Connect to stored WiFi.
2. Render boot screen, mDNS announce `claude-monitor.local`.
3. Loop forever:
   - Every 30 s, run sync cycle (see below).
   - Render frame at 1 Hz; show "updated N s ago" footer.
   - Poll BOOT button:
     - **Short press (< 1 s):** cycle to next screen.
     - **Long press (≥ 5 s):** reboot into config mode.

## Sync cycle

For each upstream (Claude, Codex):

1. Pull cookie jar from NVS.
2. HTTPS GET the upstream's usage endpoint (paths TBD — see "Endpoint
   discovery" below).
3. Inspect response:
   - **2xx + JSON content-type** → parse, update snapshot, persist any
     `Set-Cookie` values, mark source healthy.
   - **2xx + HTML content-type** → Cloudflare interstitial / challenge.
     Mark source `BLOCKED_BY_CLOUDFLARE`, keep last good snapshot.
   - **401 / 403** → cookies likely expired. Mark source `STALE_AUTH`,
     keep last good snapshot.
   - **Network error / 5xx** → mark source `UNREACHABLE`, keep last good
     snapshot.
4. Sleep until next tick.

The two upstreams sync independently; one can be healthy while the other
fails.

## Data model

Single shared struct, kept small to fit in stack/heap on classic ESP32:

```c
struct Window {
  uint32_t used;        // tokens or messages
  uint32_t limit;       // tokens or messages
  char     unit[12];    // "tokens", "messages", "M-tokens"
  int64_t  resets_at;   // unix seconds, 0 = unknown
};

struct SourceState {
  enum { OK, STALE_AUTH, BLOCKED_BY_CLOUDFLARE, UNREACHABLE, NEVER_SYNCED } status;
  int64_t last_success_at;  // unix seconds
  Window  session;          // 5h-style rolling window
  Window  weekly;           // weekly cap, optional (Claude only)
};

struct UsageSnapshot {
  SourceState claude;
  SourceState codex;
};
```

## Endpoint discovery

The internal XHR endpoints behind `claude.ai/settings/usage` and
`chatgpt.com/codex/cloud/settings/analytics` are undocumented and may change.

**Implementation step:** before writing fetcher code, open each settings page
in a logged-in browser, capture the relevant XHR request from devtools,
record:

- Full URL (path + query)
- Required headers beyond `Cookie` (likely `User-Agent`, `Accept`, possibly
  `anthropic-organization-id` or similar)
- Response JSON shape

Record both in `firmware/docs/endpoints.md` so the fetchers have a frozen
spec to code against. Re-capture if upstreams break.

## UI / display

Portrait 240×320, three screens cycled by BOOT button:

### Screen 1 — Summary (default)

```
┌────────────────────────────────┐
│ ●● Claude  Codex   14:32 WiFi  │  status dots + clock + wifi RSSI
├────────────────────────────────┤
│ CLAUDE                         │
│  Session  ████████░░  76%      │  bar = used/limit
│   152k / 200k tokens           │
│   resets in 1h 12m             │
├────────────────────────────────┤
│ CODEX                          │
│  Session  ███░░░░░░░  28%      │
│   42 / 150 messages            │
│   resets in 3h 04m             │
├────────────────────────────────┤
│ updated 12s ago                │
└────────────────────────────────┘
```

### Screen 2 — Claude detail

Full screen for Claude, includes weekly window if present, last sync
timestamp, status reason string.

### Screen 3 — Codex detail

Symmetric.

### Screen 4 — Diagnostics

WiFi SSID + RSSI, IP, mDNS name, free heap, uptime, NVS cookie age, last
status from each upstream, firmware build hash.

Render cadence is 1 Hz to keep the clock and "updated N s ago" counter
moving even when no sync happens. Frames are double-buffered into a single
`TFT_eSPI` sprite to avoid flicker.

## Status indicators

Top-bar dot color per source:

| Status | Color | Meaning |
|---|---|---|
| `OK` and `last_success_at` ≤ 90 s ago | green | live |
| `OK` and `last_success_at` > 90 s ago | yellow | drifting |
| `STALE_AUTH` | orange | re-paste cookies via config mode |
| `BLOCKED_BY_CLOUDFLARE` | red flashing | TLS-fingerprint problem, see Risks |
| `UNREACHABLE` | red | WiFi or upstream down |
| `NEVER_SYNCED` | gray | fresh boot, no data yet |

## Cookie storage

NVS namespace `cookies`, two blobs: `claude_cookie`, `codex_cookie`. Each
stored as the raw `Cookie:` header value the user pasted, plus any
`Set-Cookie` values the device has captured since (merged by cookie name,
last-write-wins).

Org UUID stored as `claude_org`.

Cookies are stored **in plaintext** in v1. Threat model: physical attacker
with the device can flash-dump it. Documented in security section.

## Security

- WiFi PSK and session cookies live in NVS, plaintext. Anyone with physical
  access and a USB cable can read them.
- The AP-mode config portal is open (no password) but only reachable when
  the user has manually entered config mode.
- HTTPS uses mbedTLS with Cloudflare's root CAs pinned in the binary. No
  custom CAs accepted.
- Device does not run any inbound services in STA mode beyond mDNS
  responder.

In v2 we can move cookies to NVS-encryption-at-rest using ESP32 flash
encryption, but that adds boot complexity and is out of scope for v1.

## Failure modes (user-visible)

| Trigger | UI | What user does |
|---|---|---|
| Cookies expired | orange dot, "re-paste cookies" on detail | Hold BOOT 5 s → config mode → paste new cookie value |
| Cloudflare blocks request | red flashing dot, "blocked: CF" on diagnostics | See Risks — may require firmware-side TLS workarounds |
| WiFi drops | red dot, last frame frozen | Auto-reconnect; surface SSID in diagnostics |
| Endpoint shape changed (parse error) | red dot, "schema mismatch" | Capture new shape, update fetcher, reflash |
| NVS corruption | falls back to config mode | Re-enter all settings |

## Risks & open questions

### R1 — Cloudflare bot management may block the device (high risk)

Both upstreams use Cloudflare. Cloudflare fingerprints TLS handshakes (JA3 /
JA4) and HTTP/2 SETTINGS frames; mbedTLS on ESP32 has a fingerprint that
matches no real browser, so Cloudflare may respond with a JS challenge page
or `403 cf-mitigated: challenge` instead of the JSON the device expects.

**Mitigation plan, in order:**

1. **Milestone 0 spike** — flash a minimal sketch that does HTTPS GET with
   real cookies to one usage endpoint and prints the response. If 200 +
   JSON, the rest of the plan proceeds unchanged. If challenge, escalate.
2. If challenged, attempt: align TLS cipher list with a Chrome ordering,
   force ALPN `h2`, set realistic `User-Agent` and `sec-ch-ua-*` headers,
   include any `cf_clearance` cookie the user can paste in. This sometimes
   suffices.
3. If still challenged, the only realistic fixes require either (a) a
   browser-fingerprint-impersonating TLS library that doesn't run on ESP32,
   or (b) reintroducing a host-side relay. v1 spec says "direct from
   device"; if (3) hits, we reconvene on architecture before writing more
   code.

This is the highest-risk item in the project and is why Milestone 0 exists.

### R2 — Endpoint shape drift

Internal XHR endpoints can change without notice. Mitigations: keep fetcher
code small and isolated, version `endpoints.md`, surface parse failures
clearly so re-capture is fast.

### R3 — Classic ESP32 TLS heap pressure

mbedTLS with a single concurrent TLS session uses ~40-50 KB heap. Doable on
ESP32 (~290 KB free heap at boot) but leaves little room. If we hit OOM, the
fix is to free the cookie jar buffer before/during TLS handshake, or move to
ESP32-S3 which has PSRAM. Track free heap in diagnostics screen from day 1.

### R4 — `__cf_bm` JS-challenge cookies

`__cf_bm` is sometimes issued via a JS challenge. ESP32 can't run JS. If
this is the form Cloudflare picks for our requests, R1 mitigation steps
apply.

## Phase 2 — visual polish (out of scope for v1)

v1 ships with a deliberately utilitarian UI: outlined bars, default GFX
fonts, four flat colors. Once the device is functional and we've lived
with the real numbers for a few days, three tiers of polish are on the
table:

- **Tier 1 — same renderer, better detail.** Smooth / anti-aliased fonts
  (TFT_eSPI's `SMOOTH_FONT` path), rounded bar caps, accent colors,
  small monochrome icons for Claude / Codex / WiFi, subtle separators.
  ~½ day, no architectural change.
- **Tier 2 — LVGL.** Replace `ui_render` with an LVGL screen tree:
  anti-aliased everything, gradients, animated bars, themed widgets,
  screen transitions. Fetchers and `ui_format` are untouched — LVGL just
  consumes the same `RenderModel`. ~40 KB extra flash, ~20 KB heap.
- **Tier 3 — bespoke artwork.** Hand-designed mockup (Figma → PNG
  sprites baked into flash), custom layout, animated transitions. Needs
  a mockup first.

The right tier is decided after v1 ships; design the polish for the
device once you know what it actually feels like to use it.

## Testing

- **Unit (host, PlatformIO `test_native`)**: JSON parser fixtures for each
  fetcher; UI state machine with synthetic snapshots; cookie jar merge logic.
- **Integration (host)**: a recorded-response harness — saved real upstream
  responses replayed against the fetcher modules, checked for stable parse.
- **On-device smoke**: render fixture snapshot from PROGMEM to verify TFT
  pinout + render pipeline before any networking is touched.
- **Manual end-to-end**: paste real cookies in config mode, verify both
  panels show live data within one sync cycle.

## Implementation phasing (preview, full plan in writing-plans next)

- **M0 — Cloudflare spike.** Minimal sketch + real cookies → can we get 200?
- **M1 — Display & UI loop.** Render fixture snapshot, button-cycle screens.
- **M2 — Config-mode portal.** AP + captive page + NVS write.
- **M3 — Fetchers + sync cycle.** Wire endpoints, parse, update snapshot.
- **M4 — Status / failure-mode polish.** Dots, footer, diagnostics screen.
- **M5 — Documentation.** README, wiring diagram, endpoints.md, build steps.

## File layout

```
esp32_usage_monitor/
├── firmware/
│   ├── platformio.ini
│   ├── src/
│   │   ├── main.cpp
│   │   ├── net.{h,cpp}
│   │   ├── claude_fetcher.{h,cpp}
│   │   ├── codex_fetcher.{h,cpp}
│   │   ├── cookies.{h,cpp}
│   │   ├── ui.{h,cpp}
│   │   ├── config_portal.{h,cpp}
│   │   └── snapshot.h
│   ├── data/                  # captive-portal HTML, embedded in flash
│   ├── test/
│   │   ├── test_native/       # host-side parser + UI tests
│   │   └── test_embedded/     # smoke tests
│   └── docs/
│       └── endpoints.md       # frozen upstream contracts
├── docs/superpowers/specs/
│   └── 2026-05-13-esp32-usage-monitor-design.md   # this file
└── README.md
```

## Toolchain

PlatformIO (already not installed on this machine — `pip install platformio`
during setup). Framework `arduino`, platform `espressif32`. Libraries:
`TFT_eSPI`, `ArduinoJson`, `WiFiManager` (only used as captive-portal
helper, not for the cookie UI which we write ourselves).

## What "done" means for v1

- Device boots into config mode on first flash.
- User pastes WiFi + Claude/Codex cookies + Claude org UUID via phone or
  laptop on the AP.
- Device reboots, connects to WiFi, and within 60 s shows live Claude and
  Codex usage with green status dots.
- Holding BOOT 5 s returns to config mode without losing other settings.
- Diagnostics screen shows enough information to debug a failure without
  reflashing.
