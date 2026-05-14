# ESP32 Claude/Codex Usage Monitor — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A standalone ESP32 + ILI9341 240×320 device that polls `claude.ai` and `chatgpt.com` directly over WiFi (using cookies stored in NVS) and renders current session usage on its TFT, updated every 30 s.

**Architecture:** ESP32 boots into either *config mode* (AP + captive portal where user pastes WiFi creds and session cookies) or *normal mode* (STA + periodic HTTPS GET to each upstream, parse JSON, update shared snapshot, render to TFT). Pure logic (formatters, state machine, JSON parser, cookie merge) is decoupled from hardware and unit-tested on the host via PlatformIO's `native` env.

**Tech Stack:** PlatformIO (espressif32 platform, arduino framework), TFT_eSPI, ArduinoJson, ESP32 mbedTLS via `WiFiClientSecure`, Preferences (NVS), ESPmDNS, ESPAsyncWebServer (config portal).

**Hard prerequisite — Milestone 0 spike must pass before Tasks 3+.** If the spike shows Cloudflare blocks the device, stop and re-open architecture discussion.

---

## File structure

```
esp32_usage_monitor/
├── firmware/
│   ├── platformio.ini
│   ├── secrets.h.example          # template; real `secrets.h` is gitignored
│   ├── src/
│   │   ├── main.cpp               # entry, mode dispatch, sync loop
│   │   ├── settings.{h,cpp}       # NVS wrapper for WiFi creds, cookies, org UUID
│   │   ├── net.{h,cpp}            # HTTPS GET + cookie jar + CF detection
│   │   ├── claude_fetcher.{h,cpp} # claude.ai endpoint → SourceState
│   │   ├── codex_fetcher.{h,cpp}  # chatgpt.com endpoint → SourceState
│   │   ├── cookies.{h,cpp}        # cookie-string parse + merge (pure)
│   │   ├── button.{h,cpp}         # short/long press detector (pure-ish)
│   │   ├── ui_state.{h,cpp}       # screen state machine (pure)
│   │   ├── ui_format.{h,cpp}      # snapshot → display strings (pure)
│   │   ├── ui_render.{h,cpp}      # ui_format output → TFT_eSPI calls
│   │   ├── config_portal.{h,cpp}  # SoftAP + captive HTML + form handler
│   │   └── snapshot.h             # shared structs: Window, SourceState, UsageSnapshot
│   ├── data/
│   │   └── portal.html            # captive portal page, embedded in flash
│   ├── test/                         # PlatformIO: one subdir per Unity runner
│   │   ├── test_cookies/test_cookies.cpp
│   │   ├── test_button/test_button.cpp
│   │   ├── test_ui_state/test_ui_state.cpp
│   │   ├── test_ui_format/test_ui_format.cpp
│   │   ├── test_claude_fetcher/test_claude_fetcher.cpp
│   │   ├── test_codex_fetcher/test_codex_fetcher.cpp
│   │   └── fixtures/
│   │       ├── claude_usage.json     # captured live response (redacted)
│   │       └── codex_usage.json
│   └── docs/
│       └── endpoints.md           # frozen contract for both upstreams
├── docs/superpowers/
│   ├── specs/2026-05-13-esp32-usage-monitor-design.md
│   └── plans/2026-05-13-esp32-usage-monitor.md   # this file
├── .gitignore
└── README.md
```

---

## Task 0: Toolchain & project skeleton

**Files:**
- Create: `.gitignore`
- Create: `firmware/platformio.ini`
- Create: `firmware/src/main.cpp` (blink-only)

- [ ] **Step 1: Install PlatformIO Core**

```bash
pip install --user platformio
~/.local/bin/pio --version
```

Expected: `PlatformIO Core, version 6.x.x`. If `pio` is not on `$PATH`, add `~/.local/bin` to `$PATH` in `~/.zshrc`.

- [ ] **Step 2: Verify your user is in the `dialout` group**

```bash
groups | tr ' ' '\n' | grep -E '^dialout$' && echo OK || echo MISSING
```

Expected: `OK`. If `MISSING`: `sudo usermod -aG dialout $USER` then log out and back in. Tested earlier — `/dev/ttyUSB0` is already accessible.

- [ ] **Step 3: Write `.gitignore`**

```gitignore
firmware/.pio/
firmware/secrets.h
firmware/.vscode/
*.swp
.DS_Store
```

- [ ] **Step 4: Write `firmware/platformio.ini`**

```ini
[platformio]
default_envs = esp32dev

[env:esp32dev]
platform = espressif32
board = esp32dev
framework = arduino
monitor_speed = 115200
upload_speed = 921600
upload_port = /dev/ttyUSB0
monitor_port = /dev/ttyUSB0
board_build.partitions = min_spiffs.csv
lib_deps =
    bodmer/TFT_eSPI@^2.5.43
    bblanchon/ArduinoJson@^7.0.4
    me-no-dev/ESPAsyncWebServer@^1.2.4
    me-no-dev/AsyncTCP@^1.1.1
build_flags =
    -DUSER_SETUP_LOADED=1
    -DILI9341_DRIVER=1
    -DTFT_WIDTH=240
    -DTFT_HEIGHT=320
    -DTFT_MISO=19
    -DTFT_MOSI=23
    -DTFT_SCLK=18
    -DTFT_CS=15
    -DTFT_DC=2
    -DTFT_RST=4
    -DSPI_FREQUENCY=40000000
    -DLOAD_GLCD=1
    -DLOAD_FONT2=1
    -DLOAD_FONT4=1
    -DLOAD_FONT6=1
    -DLOAD_FONT7=1
    -DLOAD_FONT8=1
    -DLOAD_GFXFF=1
    -DSMOOTH_FONT=1

[env:native]
platform = native
test_framework = unity
test_build_src = yes
build_src_filter = +<cookies.cpp> +<button.cpp> +<ui_state.cpp> +<ui_format.cpp> +<claude_fetcher.cpp> +<codex_fetcher.cpp>
build_flags =
    -std=gnu++17
    -DUNIT_TEST=1
lib_deps =
    bblanchon/ArduinoJson@^7.0.4
```

> **Wiring note:** `TFT_MISO/MOSI/SCLK/CS/DC/RST` above assume a standard ESP32 dev board pinout. If your wiring differs, change these defines now — TFT_eSPI compiles them in.

- [ ] **Step 5: Write minimal `firmware/src/main.cpp`**

```cpp
#include <Arduino.h>

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  delay(500);
  Serial.println("[boot] esp32_usage_monitor skeleton");
}

void loop() {
  digitalWrite(LED_BUILTIN, HIGH);
  delay(500);
  digitalWrite(LED_BUILTIN, LOW);
  delay(500);
  Serial.println("[tick]");
}
```

- [ ] **Step 6: Build, flash, verify**

```bash
cd firmware
pio run -e esp32dev -t upload
pio device monitor -e esp32dev
```

Expected: serial prints `[boot] esp32_usage_monitor skeleton` then `[tick]` once a second. Builtin LED blinks. Press `Ctrl+]` to quit monitor.

If upload fails with `Failed to connect to ESP32: Wrong boot mode`, hold BOOT during upload, or add `--before default_reset --after hard_reset` flags.

- [ ] **Step 7: Commit**

```bash
cd ..
git add .gitignore firmware/platformio.ini firmware/src/main.cpp
git commit -m "chore(firmware): project skeleton, blink test"
```

---

## Task 1: Capture upstream endpoints into fixtures

This is a manual data-collection task. Output is two redacted JSON fixtures and `firmware/docs/endpoints.md`. **No code is shipped yet** — but every subsequent task depends on this.

**Files:**
- Create: `firmware/test/fixtures/claude_usage.json`
- Create: `firmware/test/fixtures/codex_usage.json`
- Create: `firmware/docs/endpoints.md`

- [ ] **Step 1: Capture the Claude usage XHR**

1. Open Chrome/Firefox, log in to `claude.ai`.
2. Open DevTools → Network tab → filter `Fetch/XHR`.
3. Navigate to `https://claude.ai/settings/usage`.
4. Identify the request whose response contains usage numbers (path likely contains `usage`, `limits`, or `organization`). There may be more than one — copy *every* `claude.ai/api/...` request that fires on that page.
5. For each: right-click → Copy → Copy as cURL.
6. Save the response body as `firmware/test/fixtures/claude_usage.json`. **Redact** any PII (email, IDs you don't want in git) — but keep the shape intact.
7. Note the org UUID — it appears in the URL path like `/api/organizations/<uuid>/...`.

- [ ] **Step 2: Capture the Codex usage XHR**

Same procedure at `https://chatgpt.com/codex/cloud/settings/analytics#usage`. Save the relevant response body to `firmware/test/fixtures/codex_usage.json`.

- [ ] **Step 3: Write `firmware/docs/endpoints.md`**

Use this exact template, filling in the captured values:

```markdown
# Upstream endpoints — frozen contract

> Captured 2026-05-13. Re-capture if the device starts returning `schema mismatch`.

## Claude

- **URL:** `https://claude.ai/api/organizations/<ORG_UUID>/...` (paste full path)
- **Method:** GET
- **Required headers:**
  - `Cookie: <session cookie blob>`
  - `User-Agent: Mozilla/5.0 ...` (the exact UA your browser sent)
  - `Accept: application/json`
  - (list any others copied from cURL)
- **Response fields used by firmware:**
  - `<json.path.to.session_used>` → `Window.used`
  - `<json.path.to.session_limit>` → `Window.limit`
  - `<json.path.to.session_resets_at>` → `Window.resets_at` (ISO 8601)
  - `<json.path.to.weekly_used>` → `Window.used` (weekly)
  - `<json.path.to.weekly_limit>` → `Window.limit` (weekly)
  - `<json.path.to.weekly_resets_at>` → `Window.resets_at` (weekly)

## Codex

- **URL:** `https://chatgpt.com/...` (paste full path)
- **Method:** GET
- **Required headers:** (same pattern as above)
- **Response fields used by firmware:**
  - `<json.path.to.used>` → `Window.used`
  - `<json.path.to.limit>` → `Window.limit`
  - `<json.path.to.resets_at>` → `Window.resets_at`
```

- [ ] **Step 4: Commit**

```bash
git add firmware/test/fixtures/ firmware/docs/endpoints.md
git commit -m "docs(firmware): capture upstream endpoints and fixtures"
```

---

## Task 2: Milestone 0 — Cloudflare spike (DECISION POINT)

A throwaway sketch that hardcodes WiFi creds + a real session cookie + the captured Claude endpoint URL, performs one HTTPS GET, and dumps the response over Serial. **If this returns 200 + JSON, proceed. If it returns HTML / 403 / `cf-mitigated`, stop and re-discuss architecture.**

**Files:**
- Create: `firmware/secrets.h` (gitignored — your real creds)
- Create: `firmware/secrets.h.example` (committed template)
- Modify: `firmware/src/main.cpp` (replace blink with spike)

- [ ] **Step 1: Write `firmware/secrets.h.example`**

```cpp
#pragma once
// Copy to secrets.h and fill in.
#define WIFI_SSID         "your-wifi"
#define WIFI_PASSWORD     "your-psk"
#define CLAUDE_COOKIE     "sessionKey=...; lastActiveOrg=...; __cf_bm=..."
#define CLAUDE_ENDPOINT   "https://claude.ai/api/organizations/<uuid>/usage"
#define CLAUDE_USER_AGENT "Mozilla/5.0 (...)"
```

- [ ] **Step 2: Create your real `firmware/secrets.h`**

```bash
cp firmware/secrets.h.example firmware/secrets.h
# edit firmware/secrets.h with real WiFi + cookie + endpoint
```

Verify it's gitignored:

```bash
git check-ignore firmware/secrets.h && echo "ignored OK"
```

- [ ] **Step 3: Cloudflare root CA — get the PEM**

```bash
curl -s https://curl.se/ca/cacert.pem -o /tmp/cacert.pem
grep -A 30 "ISRG Root X1" /tmp/cacert.pem | head -40
```

We'll embed `ISRG_Root_X1` (Let's Encrypt's root, used by Cloudflare). Note that Cloudflare also uses CloudFlare/DigiCert chains for some properties — we may need both. For the spike, pass `setInsecure()` first to bypass certificate verification entirely, then tighten in Task 7 (`net` module).

- [ ] **Step 4: Replace `firmware/src/main.cpp` with the spike**

```cpp
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include "../secrets.h"

static void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("[wifi] connecting to %s ", WIFI_SSID);
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 30000) {
    Serial.print('.');
    delay(500);
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("[wifi] OK  ip=%s rssi=%d\n",
                  WiFi.localIP().toString().c_str(), WiFi.RSSI());
  } else {
    Serial.println("[wifi] FAILED");
  }
}

static void probeClaude() {
  WiFiClientSecure client;
  client.setInsecure();  // spike only — Task 7 pins a real CA
  client.setTimeout(15000);

  HTTPClient http;
  Serial.printf("[probe] GET %s\n", CLAUDE_ENDPOINT);
  if (!http.begin(client, CLAUDE_ENDPOINT)) {
    Serial.println("[probe] http.begin failed");
    return;
  }
  http.addHeader("Cookie", CLAUDE_COOKIE);
  http.addHeader("User-Agent", CLAUDE_USER_AGENT);
  http.addHeader("Accept", "application/json");
  http.collectHeaders((const char*[]){"content-type","cf-mitigated","set-cookie"}, 3);

  int status = http.GET();
  Serial.printf("[probe] status=%d\n", status);
  for (int i = 0; i < http.headers(); ++i) {
    Serial.printf("[probe] %s: %s\n",
                  http.headerName(i).c_str(), http.header(i).c_str());
  }
  String body = http.getString();
  Serial.printf("[probe] body[%u]:\n", body.length());
  Serial.println(body.substring(0, 2000));   // first 2 KB only
  http.end();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("[boot] cloudflare spike");
  connectWiFi();
  if (WiFi.status() == WL_CONNECTED) probeClaude();
}

void loop() {
  delay(60000);
  if (WiFi.status() == WL_CONNECTED) probeClaude();
}
```

- [ ] **Step 5: Flash and observe**

```bash
cd firmware
pio run -e esp32dev -t upload
pio device monitor -e esp32dev
```

Expected outcomes:

| Outcome | What you see | Verdict |
|---|---|---|
| **PASS** | `status=200`, `content-type: application/json`, body starts with `{` and contains your usage numbers | Proceed to Task 3. |
| **FAIL — auth** | `status=401` or `403` with JSON `{"error":"..."}` | Cookie is wrong/expired. Re-capture and retry. |
| **FAIL — Cloudflare** | `status=403` with `cf-mitigated: challenge`, or `status=200` but body is HTML starting with `<!DOCTYPE html>` containing `cf_chl_opt` or `Just a moment...` | **Stop.** Re-open architecture discussion. The device-direct approach won't work without TLS-fingerprint workarounds that don't exist for ESP32. |
| **FAIL — TLS** | `[HTTPS] connection refused / handshake failed` | Try removing `setInsecure()` and using `setCACertBundle()` from `esp_crt_bundle_attach`. If still failing on classic ESP32, this is the heap-pressure risk (R3). |

- [ ] **Step 6: Record the spike result**

Add a line to `firmware/docs/endpoints.md`:

```markdown
## Spike result (2026-05-13)

- Status: <200 / 403 / etc>
- Verdict: <PASS / FAIL-auth / FAIL-cloudflare / FAIL-tls>
- Notes: <free-form observations>
```

- [ ] **Step 7: Commit (PASS path only)**

```bash
git add firmware/secrets.h.example firmware/src/main.cpp firmware/docs/endpoints.md
git commit -m "spike(firmware): Milestone 0 — direct HTTPS to claude.ai works"
```

**If FAIL: do not commit the spike onto main. Open a discussion thread and revisit the spec.**

---

## Task 3: Shared snapshot types

Pure header. Used by every subsequent module.

**Files:**
- Create: `firmware/src/snapshot.h`

- [ ] **Step 1: Write `firmware/src/snapshot.h`**

```cpp
#pragma once
#include <stdint.h>

namespace usage {

struct Window {
  uint32_t used = 0;
  uint32_t limit = 0;
  char     unit[12] = "";        // "tokens", "messages", "M-tokens"
  int64_t  resets_at = 0;        // unix seconds, 0 = unknown
  bool     present = false;      // false ⇒ omit from UI
};

enum class Status : uint8_t {
  NEVER_SYNCED = 0,
  OK,
  STALE_AUTH,
  BLOCKED_BY_CLOUDFLARE,
  UNREACHABLE,
};

struct SourceState {
  Status   status = Status::NEVER_SYNCED;
  int64_t  last_success_at = 0;
  Window   session;
  Window   weekly;
};

struct UsageSnapshot {
  SourceState claude;
  SourceState codex;
};

}  // namespace usage
```

- [ ] **Step 2: Confirm native env compiles**

```bash
cd firmware
pio run -e native
```

Expected: links nothing (no main yet) and exits clean; or warns "no source files". That's fine — header isn't compiled standalone.

- [ ] **Step 3: Commit**

```bash
git add firmware/src/snapshot.h
git commit -m "feat(firmware): shared UsageSnapshot types"
```

---

## Task 4: `cookies` module — parse + merge (TDD on native)

Pure logic: parse a `Cookie:` header value into name→value pairs, merge `Set-Cookie` updates back in, serialize to header form.

**Files:**
- Create: `firmware/src/cookies.h`
- Create: `firmware/src/cookies.cpp`
- Create: `firmware/test/test_cookies/test_cookies.cpp`

- [ ] **Step 1: Write failing test `firmware/test/test_cookies/test_cookies.cpp`**

```cpp
#include <unity.h>
#include <string>
#include "cookies.h"

using usage::CookieJar;

void test_parse_simple_pair(void) {
  CookieJar j;
  j.parseHeader("a=1; b=2");
  TEST_ASSERT_EQUAL_STRING("1", j.get("a").c_str());
  TEST_ASSERT_EQUAL_STRING("2", j.get("b").c_str());
}

void test_merge_set_cookie_overwrites(void) {
  CookieJar j;
  j.parseHeader("sess=old; other=keep");
  j.applySetCookie("sess=new; Path=/; HttpOnly");
  TEST_ASSERT_EQUAL_STRING("new", j.get("sess").c_str());
  TEST_ASSERT_EQUAL_STRING("keep", j.get("other").c_str());
}

void test_serialize_round_trip(void) {
  CookieJar j;
  j.parseHeader("a=1; b=2");
  std::string s = j.toHeader();
  // order-independent check
  TEST_ASSERT_TRUE(s.find("a=1") != std::string::npos);
  TEST_ASSERT_TRUE(s.find("b=2") != std::string::npos);
}

void test_empty_and_whitespace(void) {
  CookieJar j;
  j.parseHeader("");
  TEST_ASSERT_EQUAL_STRING("", j.get("a").c_str());
  j.parseHeader("  x = 7 ;  y= 8 ");
  TEST_ASSERT_EQUAL_STRING("7", j.get("x").c_str());
  TEST_ASSERT_EQUAL_STRING("8", j.get("y").c_str());
}

void test_set_cookie_with_attributes(void) {
  CookieJar j;
  j.applySetCookie("__cf_bm=abc; Path=/; Expires=Wed, 21 Oct 2026 07:28:00 GMT; HttpOnly; Secure");
  TEST_ASSERT_EQUAL_STRING("abc", j.get("__cf_bm").c_str());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_parse_simple_pair);
  RUN_TEST(test_merge_set_cookie_overwrites);
  RUN_TEST(test_serialize_round_trip);
  RUN_TEST(test_empty_and_whitespace);
  RUN_TEST(test_set_cookie_with_attributes);
  return UNITY_END();
}
```

- [ ] **Step 2: Run test, verify failure**

```bash
cd firmware
pio test -e native -f test_cookies
```

Expected: build error "cookies.h: No such file or directory".

- [ ] **Step 3: Write `firmware/src/cookies.h`**

```cpp
#pragma once
#include <map>
#include <string>

namespace usage {

class CookieJar {
 public:
  void parseHeader(const std::string& header);    // "a=1; b=2"
  void applySetCookie(const std::string& sc);     // "name=val; Path=/; ..."
  std::string get(const std::string& name) const;
  std::string toHeader() const;                   // "a=1; b=2"
  bool empty() const { return cookies_.empty(); }
  std::size_t size() const { return cookies_.size(); }

 private:
  std::map<std::string, std::string> cookies_;
};

}  // namespace usage
```

- [ ] **Step 4: Write `firmware/src/cookies.cpp`**

```cpp
#include "cookies.h"

namespace usage {

static std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t");
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t");
  return s.substr(a, b - a + 1);
}

void CookieJar::parseHeader(const std::string& header) {
  size_t i = 0;
  while (i < header.size()) {
    size_t end = header.find(';', i);
    if (end == std::string::npos) end = header.size();
    std::string pair = header.substr(i, end - i);
    size_t eq = pair.find('=');
    if (eq != std::string::npos) {
      std::string k = trim(pair.substr(0, eq));
      std::string v = trim(pair.substr(eq + 1));
      if (!k.empty()) cookies_[k] = v;
    }
    i = end + 1;
  }
}

void CookieJar::applySetCookie(const std::string& sc) {
  // First pair is the cookie itself; remainder is attributes (ignored for storage).
  size_t end = sc.find(';');
  std::string pair = (end == std::string::npos) ? sc : sc.substr(0, end);
  size_t eq = pair.find('=');
  if (eq == std::string::npos) return;
  std::string k = trim(pair.substr(0, eq));
  std::string v = trim(pair.substr(eq + 1));
  if (!k.empty()) cookies_[k] = v;
}

std::string CookieJar::get(const std::string& name) const {
  auto it = cookies_.find(name);
  return it == cookies_.end() ? "" : it->second;
}

std::string CookieJar::toHeader() const {
  std::string out;
  for (auto& kv : cookies_) {
    if (!out.empty()) out += "; ";
    out += kv.first + "=" + kv.second;
  }
  return out;
}

}  // namespace usage
```

- [ ] **Step 5: Run tests, verify pass**

```bash
pio test -e native -f test_cookies
```

Expected: `5 Tests 0 Failures 0 Ignored`.

- [ ] **Step 6: Commit**

```bash
git add firmware/src/cookies.h firmware/src/cookies.cpp firmware/test/test_cookies/test_cookies.cpp
git commit -m "feat(firmware): cookie jar parse/merge with native tests"
```

---

## Task 5: `button` module — short/long press detector (TDD on native)

Pure FSM driven by sampled GPIO states + monotonic timestamps. Hardware integration is a one-liner in `main.cpp`.

**Files:**
- Create: `firmware/src/button.h`
- Create: `firmware/src/button.cpp`
- Create: `firmware/test/test_button/test_button.cpp`

- [ ] **Step 1: Write failing test**

```cpp
#include <unity.h>
#include "button.h"

using usage::ButtonFSM;
using usage::ButtonEvent;

void test_no_press_yields_none(void) {
  ButtonFSM b;
  TEST_ASSERT_EQUAL(int(ButtonEvent::None), int(b.update(false, 1000)));
}

void test_short_press_fires_on_release(void) {
  ButtonFSM b;
  b.update(true, 1000);   // press
  b.update(true, 1100);   // still pressed
  TEST_ASSERT_EQUAL(int(ButtonEvent::ShortPress),
                    int(b.update(false, 1200))); // release
}

void test_long_press_fires_after_5s_held(void) {
  ButtonFSM b;
  b.update(true, 1000);
  b.update(true, 3000);
  TEST_ASSERT_EQUAL(int(ButtonEvent::LongPress),
                    int(b.update(true, 6001)));
  // After firing, release should not double-fire short press.
  TEST_ASSERT_EQUAL(int(ButtonEvent::None),
                    int(b.update(false, 6200)));
}

void test_debounce_glitch_ignored(void) {
  ButtonFSM b;
  b.update(true, 1000);
  b.update(false, 1010);   // < 30 ms debounce
  b.update(true, 1020);
  TEST_ASSERT_EQUAL(int(ButtonEvent::ShortPress),
                    int(b.update(false, 1200)));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_no_press_yields_none);
  RUN_TEST(test_short_press_fires_on_release);
  RUN_TEST(test_long_press_fires_after_5s_held);
  RUN_TEST(test_debounce_glitch_ignored);
  return UNITY_END();
}
```

- [ ] **Step 2: Run, verify fail**

```bash
pio test -e native -f test_button
```

Expected: `button.h: No such file or directory`.

- [ ] **Step 3: Write `firmware/src/button.h`**

```cpp
#pragma once
#include <stdint.h>

namespace usage {

enum class ButtonEvent : uint8_t { None, ShortPress, LongPress };

class ButtonFSM {
 public:
  // pressed: current debounced read of the button (true = down)
  // now_ms:  monotonic time in milliseconds
  ButtonEvent update(bool pressed, uint32_t now_ms);

 private:
  bool     down_ = false;
  uint32_t down_at_ = 0;
  uint32_t last_change_ = 0;
  bool     long_fired_ = false;

  static constexpr uint32_t kDebounceMs = 30;
  static constexpr uint32_t kLongMs     = 5000;
};

}  // namespace usage
```

- [ ] **Step 4: Write `firmware/src/button.cpp`**

```cpp
#include "button.h"

namespace usage {

ButtonEvent ButtonFSM::update(bool pressed, uint32_t now_ms) {
  // Debounce: ignore changes within kDebounceMs of last_change_.
  if (pressed != down_) {
    if (now_ms - last_change_ < kDebounceMs) {
      return ButtonEvent::None;
    }
    last_change_ = now_ms;
    if (pressed) {
      down_ = true;
      down_at_ = now_ms;
      long_fired_ = false;
      return ButtonEvent::None;
    } else {
      down_ = false;
      if (long_fired_) {
        return ButtonEvent::None;          // release after long press: no event
      }
      return ButtonEvent::ShortPress;
    }
  }
  // Still pressed: check for long-press timeout.
  if (down_ && !long_fired_ && now_ms - down_at_ >= kLongMs) {
    long_fired_ = true;
    return ButtonEvent::LongPress;
  }
  return ButtonEvent::None;
}

}  // namespace usage
```

- [ ] **Step 5: Run, verify pass**

```bash
pio test -e native -f test_button
```

Expected: `4 Tests 0 Failures 0 Ignored`.

- [ ] **Step 6: Commit**

```bash
git add firmware/src/button.h firmware/src/button.cpp firmware/test/test_button/test_button.cpp
git commit -m "feat(firmware): debounced short/long-press button FSM"
```

---

## Task 6: `ui_state` module — screen state machine (TDD on native)

Holds current screen index, processes `ButtonEvent`, requests config-mode reboot on long press.

**Files:**
- Create: `firmware/src/ui_state.h`
- Create: `firmware/src/ui_state.cpp`
- Create: `firmware/test/test_ui_state/test_ui_state.cpp`

- [ ] **Step 1: Write failing test**

```cpp
#include <unity.h>
#include "ui_state.h"
#include "button.h"

using usage::UiState;
using usage::Screen;
using usage::ButtonEvent;

void test_starts_on_summary(void) {
  UiState s;
  TEST_ASSERT_EQUAL(int(Screen::Summary), int(s.screen()));
  TEST_ASSERT_FALSE(s.consumeConfigRequest());
}

void test_short_press_cycles_screens(void) {
  UiState s;
  s.apply(ButtonEvent::ShortPress);
  TEST_ASSERT_EQUAL(int(Screen::ClaudeDetail), int(s.screen()));
  s.apply(ButtonEvent::ShortPress);
  TEST_ASSERT_EQUAL(int(Screen::CodexDetail), int(s.screen()));
  s.apply(ButtonEvent::ShortPress);
  TEST_ASSERT_EQUAL(int(Screen::Diagnostics), int(s.screen()));
  s.apply(ButtonEvent::ShortPress);
  TEST_ASSERT_EQUAL(int(Screen::Summary), int(s.screen()));  // wraps
}

void test_long_press_requests_config(void) {
  UiState s;
  s.apply(ButtonEvent::LongPress);
  TEST_ASSERT_TRUE(s.consumeConfigRequest());
  TEST_ASSERT_FALSE(s.consumeConfigRequest());  // one-shot
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_starts_on_summary);
  RUN_TEST(test_short_press_cycles_screens);
  RUN_TEST(test_long_press_requests_config);
  return UNITY_END();
}
```

- [ ] **Step 2: Run, fail**

```bash
pio test -e native -f test_ui_state
```

- [ ] **Step 3: Write `firmware/src/ui_state.h`**

```cpp
#pragma once
#include <stdint.h>
#include "button.h"

namespace usage {

enum class Screen : uint8_t { Summary = 0, ClaudeDetail, CodexDetail, Diagnostics };

class UiState {
 public:
  Screen screen() const { return screen_; }
  void apply(ButtonEvent ev);
  bool consumeConfigRequest();  // one-shot

 private:
  Screen screen_ = Screen::Summary;
  bool   config_requested_ = false;
};

}  // namespace usage
```

- [ ] **Step 4: Write `firmware/src/ui_state.cpp`**

```cpp
#include "ui_state.h"

namespace usage {

void UiState::apply(ButtonEvent ev) {
  switch (ev) {
    case ButtonEvent::ShortPress:
      screen_ = static_cast<Screen>((static_cast<uint8_t>(screen_) + 1) % 4);
      break;
    case ButtonEvent::LongPress:
      config_requested_ = true;
      break;
    case ButtonEvent::None:
      break;
  }
}

bool UiState::consumeConfigRequest() {
  bool r = config_requested_;
  config_requested_ = false;
  return r;
}

}  // namespace usage
```

- [ ] **Step 5: Run, pass**

```bash
pio test -e native -f test_ui_state
```

Expected: `3 Tests 0 Failures 0 Ignored`.

- [ ] **Step 6: Commit**

```bash
git add firmware/src/ui_state.h firmware/src/ui_state.cpp firmware/test/test_ui_state/test_ui_state.cpp
git commit -m "feat(firmware): UI screen state machine"
```

---

## Task 7: `ui_format` module — snapshot → display strings (TDD on native)

Pure transformer: given a `UsageSnapshot`, `Screen`, and `now_unix`, produce a `RenderModel` (plain text strings + bar percentages + colors). The renderer module consumes this. Native-testable.

**Files:**
- Create: `firmware/src/ui_format.h`
- Create: `firmware/src/ui_format.cpp`
- Create: `firmware/test/test_ui_format/test_ui_format.cpp`

- [ ] **Step 1: Write failing test**

```cpp
#include <unity.h>
#include <string.h>
#include "snapshot.h"
#include "ui_format.h"

using namespace usage;

static UsageSnapshot makeSnap() {
  UsageSnapshot s;
  s.claude.status = Status::OK;
  s.claude.last_success_at = 1747166000;
  s.claude.session = { 152000, 200000, "tokens", 1747170000, true };
  s.claude.weekly  = { 1200000, 5000000, "M-tokens", 1747400000, true };
  s.codex.status = Status::OK;
  s.codex.last_success_at = 1747166000;
  s.codex.session = { 42, 150, "messages", 1747180000, true };
  return s;
}

void test_summary_lines(void) {
  RenderModel m = formatRender(makeSnap(), Screen::Summary, 1747166030);
  TEST_ASSERT_EQUAL_INT(76, m.claude_session_pct);   // 152/200
  TEST_ASSERT_EQUAL_INT(28, m.codex_session_pct);    // 42/150
  TEST_ASSERT_TRUE(strstr(m.claude_used, "152k") != nullptr);
  TEST_ASSERT_TRUE(strstr(m.footer, "30s") != nullptr);
}

void test_status_dot_colors(void) {
  UsageSnapshot s = makeSnap();
  s.claude.status = Status::STALE_AUTH;
  s.codex.status  = Status::BLOCKED_BY_CLOUDFLARE;
  RenderModel m = formatRender(s, Screen::Summary, 1747166030);
  TEST_ASSERT_EQUAL(int(DotColor::Orange), int(m.claude_dot));
  TEST_ASSERT_EQUAL(int(DotColor::Red),    int(m.codex_dot));
}

void test_drifting_after_90s(void) {
  UsageSnapshot s = makeSnap();
  // last_success was 1747166000; now is 100s later
  RenderModel m = formatRender(s, Screen::Summary, 1747166100);
  TEST_ASSERT_EQUAL(int(DotColor::Yellow), int(m.claude_dot));
}

void test_resets_in_human(void) {
  // resets_at = now + 1h 12m 30s
  RenderModel m = formatRender(makeSnap(), Screen::Summary, 1747165650);
  TEST_ASSERT_TRUE(strstr(m.claude_resets_in, "1h 12m") != nullptr);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_summary_lines);
  RUN_TEST(test_status_dot_colors);
  RUN_TEST(test_drifting_after_90s);
  RUN_TEST(test_resets_in_human);
  return UNITY_END();
}
```

- [ ] **Step 2: Run, fail**

```bash
pio test -e native -f test_ui_format
```

- [ ] **Step 3: Write `firmware/src/ui_format.h`**

```cpp
#pragma once
#include <stdint.h>
#include "snapshot.h"
#include "ui_state.h"

namespace usage {

enum class DotColor : uint8_t { Gray, Green, Yellow, Orange, Red };

struct RenderModel {
  Screen   screen;

  // Top bar
  DotColor claude_dot;
  DotColor codex_dot;
  char     clock[8];       // "HH:MM"
  int      wifi_rssi;

  // Claude panel
  bool     claude_present;
  int      claude_session_pct;     // 0..100, -1 if N/A
  char     claude_used[24];        // "152k / 200k tokens"
  char     claude_resets_in[24];   // "1h 12m"
  int      claude_weekly_pct;
  char     claude_weekly_used[24];

  // Codex panel
  bool     codex_present;
  int      codex_session_pct;
  char     codex_used[24];
  char     codex_resets_in[24];

  // Footer
  char     footer[40];             // "updated 12s ago"

  // Diagnostics extras (filled for Screen::Diagnostics)
  char     diag_ip[20];
  char     diag_ssid[32];
  int      diag_free_heap;
  uint32_t diag_uptime_s;
  char     diag_cookie_age[24];
  char     diag_claude_status[20];
  char     diag_codex_status[20];
};

RenderModel formatRender(const UsageSnapshot& s, Screen screen, int64_t now_unix);

// Side-effect-free helpers exposed for tests
void formatHumanDuration(int64_t seconds, char* out, size_t out_size);
void formatCount(uint32_t n, char* out, size_t out_size);     // "152k", "1.2M"
DotColor dotFor(const SourceState& s, int64_t now_unix);

}  // namespace usage
```

- [ ] **Step 4: Write `firmware/src/ui_format.cpp`**

```cpp
#include "ui_format.h"
#include <stdio.h>
#include <string.h>

namespace usage {

void formatCount(uint32_t n, char* out, size_t out_size) {
  if (n >= 1000000) snprintf(out, out_size, "%.1fM", n / 1e6);
  else if (n >= 1000) snprintf(out, out_size, "%uk", n / 1000);
  else snprintf(out, out_size, "%u", n);
}

void formatHumanDuration(int64_t seconds, char* out, size_t out_size) {
  if (seconds < 0) seconds = 0;
  int64_t h = seconds / 3600;
  int64_t m = (seconds % 3600) / 60;
  int64_t s = seconds % 60;
  if (h > 0) snprintf(out, out_size, "%lldh %02lldm", (long long)h, (long long)m);
  else if (m > 0) snprintf(out, out_size, "%lldm %02llds", (long long)m, (long long)s);
  else snprintf(out, out_size, "%llds", (long long)s);
}

DotColor dotFor(const SourceState& s, int64_t now_unix) {
  switch (s.status) {
    case Status::NEVER_SYNCED: return DotColor::Gray;
    case Status::STALE_AUTH:   return DotColor::Orange;
    case Status::BLOCKED_BY_CLOUDFLARE:
    case Status::UNREACHABLE:  return DotColor::Red;
    case Status::OK:
      return (now_unix - s.last_success_at) <= 90 ? DotColor::Green
                                                   : DotColor::Yellow;
  }
  return DotColor::Gray;
}

static int pctOf(const Window& w) {
  if (!w.present || w.limit == 0) return -1;
  uint32_t p = (uint64_t)w.used * 100ULL / w.limit;
  return p > 100 ? 100 : (int)p;
}

static void fillPanel(const SourceState& src, int64_t now,
                      int& pct, char* used, size_t used_n,
                      char* resets, size_t resets_n,
                      const char* unit_default) {
  pct = pctOf(src.session);
  if (src.session.present) {
    char u[12], l[12];
    formatCount(src.session.used,  u, sizeof(u));
    formatCount(src.session.limit, l, sizeof(l));
    snprintf(used, used_n, "%s / %s %s", u, l,
             src.session.unit[0] ? src.session.unit : unit_default);
    formatHumanDuration(src.session.resets_at - now, resets, resets_n);
  } else {
    snprintf(used, used_n, "—");
    snprintf(resets, resets_n, "—");
  }
}

RenderModel formatRender(const UsageSnapshot& s, Screen screen, int64_t now_unix) {
  RenderModel m{};
  m.screen = screen;
  m.claude_dot = dotFor(s.claude, now_unix);
  m.codex_dot  = dotFor(s.codex, now_unix);

  m.claude_present = s.claude.session.present;
  fillPanel(s.claude, now_unix,
            m.claude_session_pct,
            m.claude_used,  sizeof(m.claude_used),
            m.claude_resets_in, sizeof(m.claude_resets_in),
            "tokens");

  m.claude_weekly_pct = pctOf(s.claude.weekly);
  if (s.claude.weekly.present) {
    char u[12], l[12];
    formatCount(s.claude.weekly.used,  u, sizeof(u));
    formatCount(s.claude.weekly.limit, l, sizeof(l));
    snprintf(m.claude_weekly_used, sizeof(m.claude_weekly_used),
             "%s / %s %s", u, l, s.claude.weekly.unit);
  }

  m.codex_present = s.codex.session.present;
  fillPanel(s.codex, now_unix,
            m.codex_session_pct,
            m.codex_used,  sizeof(m.codex_used),
            m.codex_resets_in, sizeof(m.codex_resets_in),
            "messages");

  // Footer: pick the most-recent successful sync to display age.
  int64_t newest = s.claude.last_success_at > s.codex.last_success_at
                   ? s.claude.last_success_at : s.codex.last_success_at;
  if (newest == 0) {
    snprintf(m.footer, sizeof(m.footer), "never synced");
  } else {
    char age[16];
    formatHumanDuration(now_unix - newest, age, sizeof(age));
    snprintf(m.footer, sizeof(m.footer), "updated %s ago", age);
  }
  return m;
}

}  // namespace usage
```

- [ ] **Step 5: Run, pass**

```bash
pio test -e native -f test_ui_format
```

Expected: `4 Tests 0 Failures 0 Ignored`.

- [ ] **Step 6: Commit**

```bash
git add firmware/src/ui_format.h firmware/src/ui_format.cpp firmware/test/test_ui_format/test_ui_format.cpp
git commit -m "feat(firmware): pure snapshot→render-model formatter"
```

---

## Task 8: `ui_render` module — TFT drawing

Hardware-side. Takes a `RenderModel` and draws to TFT_eSPI. No unit tests — smoke-tested on device with a fixture snapshot.

**Files:**
- Create: `firmware/src/ui_render.h`
- Create: `firmware/src/ui_render.cpp`
- Modify: `firmware/src/main.cpp` (replace spike with fixture render)

- [ ] **Step 1: Write `firmware/src/ui_render.h`**

```cpp
#pragma once
#include "ui_format.h"

class TFT_eSPI;

namespace usage {

class Renderer {
 public:
  explicit Renderer(TFT_eSPI& tft) : tft_(tft) {}
  void begin();
  void draw(const RenderModel& m);

 private:
  TFT_eSPI& tft_;
  void drawTopBar(const RenderModel& m);
  void drawSummary(const RenderModel& m);
  void drawClaudeDetail(const RenderModel& m);
  void drawCodexDetail(const RenderModel& m);
  void drawDiagnostics(const RenderModel& m);
  void drawBar(int x, int y, int w, int h, int pct, uint16_t color);
  void drawDot(int x, int y, DotColor c);
};

}  // namespace usage
```

- [ ] **Step 2: Write `firmware/src/ui_render.cpp`**

```cpp
#include "ui_render.h"
#include <TFT_eSPI.h>

namespace usage {

static uint16_t colorOf(DotColor c) {
  switch (c) {
    case DotColor::Gray:   return TFT_DARKGREY;
    case DotColor::Green:  return TFT_GREEN;
    case DotColor::Yellow: return TFT_YELLOW;
    case DotColor::Orange: return TFT_ORANGE;
    case DotColor::Red:    return TFT_RED;
  }
  return TFT_WHITE;
}

void Renderer::begin() {
  tft_.init();
  tft_.setRotation(0);                       // portrait, 240 wide × 320 tall
  tft_.fillScreen(TFT_BLACK);
  tft_.setTextColor(TFT_WHITE, TFT_BLACK);
}

void Renderer::drawDot(int x, int y, DotColor c) {
  tft_.fillCircle(x, y, 6, colorOf(c));
}

void Renderer::drawBar(int x, int y, int w, int h, int pct, uint16_t color) {
  tft_.drawRect(x, y, w, h, TFT_WHITE);
  int fill = pct < 0 ? 0 : (pct > 100 ? 100 : pct);
  int fw = (w - 2) * fill / 100;
  tft_.fillRect(x + 1, y + 1, fw, h - 2, color);
  tft_.fillRect(x + 1 + fw, y + 1, (w - 2) - fw, h - 2, TFT_BLACK);
}

void Renderer::drawTopBar(const RenderModel& m) {
  tft_.fillRect(0, 0, 240, 20, TFT_BLACK);
  drawDot(12, 10, m.claude_dot);
  drawDot(30, 10, m.codex_dot);
  tft_.setTextDatum(TR_DATUM);
  tft_.setFreeFont(&FreeSans9pt7b);
  tft_.drawString(m.clock, 232, 4);
}

void Renderer::drawSummary(const RenderModel& m) {
  tft_.setFreeFont(&FreeSans9pt7b);
  tft_.setTextDatum(TL_DATUM);

  int y = 30;
  tft_.fillRect(0, y, 240, 130, TFT_BLACK);
  tft_.drawString("CLAUDE", 8, y);
  if (m.claude_present) {
    drawBar(8, y + 22, 224, 16, m.claude_session_pct, TFT_GREEN);
    tft_.drawString(m.claude_used,      8, y + 46);
    tft_.drawString(m.claude_resets_in, 8, y + 68);
  } else {
    tft_.drawString("(no data)", 8, y + 30);
  }

  y = 170;
  tft_.fillRect(0, y, 240, 130, TFT_BLACK);
  tft_.drawString("CODEX", 8, y);
  if (m.codex_present) {
    drawBar(8, y + 22, 224, 16, m.codex_session_pct, TFT_CYAN);
    tft_.drawString(m.codex_used,      8, y + 46);
    tft_.drawString(m.codex_resets_in, 8, y + 68);
  } else {
    tft_.drawString("(no data)", 8, y + 30);
  }

  tft_.fillRect(0, 300, 240, 20, TFT_BLACK);
  tft_.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft_.drawString(m.footer, 8, 302);
  tft_.setTextColor(TFT_WHITE, TFT_BLACK);
}

void Renderer::drawClaudeDetail(const RenderModel& m) {
  tft_.fillRect(0, 20, 240, 300, TFT_BLACK);
  tft_.setFreeFont(&FreeSansBold12pt7b);
  tft_.drawString("CLAUDE", 8, 28);
  tft_.setFreeFont(&FreeSans9pt7b);
  if (m.claude_present) {
    tft_.drawString("Session", 8, 60);
    drawBar(8, 84, 224, 18, m.claude_session_pct, TFT_GREEN);
    tft_.drawString(m.claude_used, 8, 108);
    tft_.drawString("resets in", 8, 132);
    tft_.drawString(m.claude_resets_in, 100, 132);

    if (m.claude_weekly_pct >= 0) {
      tft_.drawString("Weekly", 8, 170);
      drawBar(8, 194, 224, 18, m.claude_weekly_pct, TFT_BLUE);
      tft_.drawString(m.claude_weekly_used, 8, 218);
    }
  } else {
    tft_.drawString("(no data)", 8, 80);
  }
}

void Renderer::drawCodexDetail(const RenderModel& m) {
  tft_.fillRect(0, 20, 240, 300, TFT_BLACK);
  tft_.setFreeFont(&FreeSansBold12pt7b);
  tft_.drawString("CODEX", 8, 28);
  tft_.setFreeFont(&FreeSans9pt7b);
  if (m.codex_present) {
    tft_.drawString("Session", 8, 60);
    drawBar(8, 84, 224, 18, m.codex_session_pct, TFT_CYAN);
    tft_.drawString(m.codex_used, 8, 108);
    tft_.drawString("resets in", 8, 132);
    tft_.drawString(m.codex_resets_in, 100, 132);
  } else {
    tft_.drawString("(no data)", 8, 80);
  }
}

void Renderer::drawDiagnostics(const RenderModel& m) {
  tft_.fillRect(0, 20, 240, 300, TFT_BLACK);
  tft_.setFreeFont(&FreeSansBold12pt7b);
  tft_.drawString("DIAGNOSTICS", 8, 28);
  tft_.setFreeFont(&FreeSans9pt7b);
  int y = 60;
  char line[64];
  snprintf(line, sizeof(line), "ssid:   %s", m.diag_ssid); tft_.drawString(line, 8, y); y += 22;
  snprintf(line, sizeof(line), "ip:     %s", m.diag_ip);   tft_.drawString(line, 8, y); y += 22;
  snprintf(line, sizeof(line), "rssi:   %d dBm", m.wifi_rssi); tft_.drawString(line, 8, y); y += 22;
  snprintf(line, sizeof(line), "heap:   %d B",   m.diag_free_heap); tft_.drawString(line, 8, y); y += 22;
  snprintf(line, sizeof(line), "uptime: %us",   (unsigned)m.diag_uptime_s); tft_.drawString(line, 8, y); y += 22;
  snprintf(line, sizeof(line), "claude: %s", m.diag_claude_status); tft_.drawString(line, 8, y); y += 22;
  snprintf(line, sizeof(line), "codex:  %s", m.diag_codex_status);  tft_.drawString(line, 8, y); y += 22;
  snprintf(line, sizeof(line), "cookies age: %s", m.diag_cookie_age); tft_.drawString(line, 8, y);
}

void Renderer::draw(const RenderModel& m) {
  drawTopBar(m);
  switch (m.screen) {
    case Screen::Summary:      drawSummary(m); break;
    case Screen::ClaudeDetail: drawClaudeDetail(m); break;
    case Screen::CodexDetail:  drawCodexDetail(m); break;
    case Screen::Diagnostics:  drawDiagnostics(m); break;
  }
}

}  // namespace usage
```

- [ ] **Step 3: Replace `firmware/src/main.cpp` with a fixture-render smoke test**

```cpp
#include <Arduino.h>
#include <TFT_eSPI.h>
#include "snapshot.h"
#include "ui_format.h"
#include "ui_render.h"

using namespace usage;

static TFT_eSPI tft;
static Renderer renderer(tft);

static UsageSnapshot fixture() {
  UsageSnapshot s;
  s.claude.status = Status::OK;
  s.claude.last_success_at = 100;
  s.claude.session = { 152000, 200000, "tokens", 100 + 4320, true };
  s.claude.weekly  = { 1200000, 5000000, "M-tokens", 100 + 600000, true };
  s.codex.status = Status::OK;
  s.codex.last_success_at = 100;
  s.codex.session = { 42, 150, "messages", 100 + 11000, true };
  return s;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  renderer.begin();
  RenderModel m = formatRender(fixture(), Screen::Summary, 130);
  strncpy(m.clock, "14:32", sizeof(m.clock));
  renderer.draw(m);
}

void loop() { delay(1000); }
```

- [ ] **Step 4: Flash, observe**

```bash
cd firmware
pio run -e esp32dev -t upload
pio device monitor -e esp32dev
```

Expected: TFT shows two panels with green/cyan bars and labels. Troubleshooting:

- Screen blank → check `TFT_CS`, `TFT_DC`, `TFT_RST` GPIOs in `platformio.ini`.
- Screen mirrored / rotated wrong → adjust `tft_.setRotation(0|1|2|3)` in `Renderer::begin()`.
- Colors inverted (red↔blue) → swap `-DILI9341_DRIVER=1` for `-DILI9341_2_DRIVER=1` in `platformio.ini` and rebuild.
- Garbled output → SPI frequency too high; drop `SPI_FREQUENCY` from 40000000 to 27000000.

- [ ] **Step 5: Cycle through all 4 screens manually**

Edit the `Screen::Summary` in `setup()` to each of `ClaudeDetail`, `CodexDetail`, `Diagnostics`, re-flash, and confirm each renders. Then put it back to `Summary`. (Task 11 wires the button.)

- [ ] **Step 6: Commit**

```bash
git add firmware/src/ui_render.h firmware/src/ui_render.cpp firmware/src/main.cpp
git commit -m "feat(firmware): TFT renderer with all four screens"
```

---

## Task 9: `settings` module — NVS wrapper

Stores WiFi creds, Claude cookie, Claude org UUID, Codex cookie. Hardware-side; smoke-tested via Serial roundtrip.

**Files:**
- Create: `firmware/src/settings.h`
- Create: `firmware/src/settings.cpp`

- [ ] **Step 1: Write `firmware/src/settings.h`**

```cpp
#pragma once
#include <Arduino.h>

namespace usage {

class Settings {
 public:
  void begin();          // opens NVS namespace "usage"

  // WiFi
  String wifiSsid();
  String wifiPassword();
  void   setWifi(const String& ssid, const String& password);
  bool   hasWifi();

  // Claude
  String claudeCookie();
  String claudeOrg();
  void   setClaude(const String& cookie, const String& org);
  bool   hasClaude();

  // Codex
  String codexCookie();
  void   setCodex(const String& cookie);
  bool   hasCodex();

  // Set-Cookie merge
  void   updateClaudeCookie(const String& serialized);
  void   updateCodexCookie(const String& serialized);

  // Wipe all (for "factory reset" via long-long-press, future)
  void   clearAll();
};

}  // namespace usage
```

- [ ] **Step 2: Write `firmware/src/settings.cpp`**

```cpp
#include "settings.h"
#include <Preferences.h>

namespace usage {

static Preferences prefs;

void Settings::begin() { prefs.begin("usage", false); }

String Settings::wifiSsid()      { return prefs.getString("wifi_ssid", ""); }
String Settings::wifiPassword()  { return prefs.getString("wifi_pw", ""); }
void   Settings::setWifi(const String& s, const String& p) {
  prefs.putString("wifi_ssid", s);
  prefs.putString("wifi_pw", p);
}
bool Settings::hasWifi() { return wifiSsid().length() > 0; }

String Settings::claudeCookie() { return prefs.getString("c_cookie", ""); }
String Settings::claudeOrg()    { return prefs.getString("c_org", ""); }
void Settings::setClaude(const String& c, const String& o) {
  prefs.putString("c_cookie", c);
  prefs.putString("c_org", o);
}
bool Settings::hasClaude() { return claudeCookie().length() > 0; }

String Settings::codexCookie() { return prefs.getString("x_cookie", ""); }
void   Settings::setCodex(const String& c) { prefs.putString("x_cookie", c); }
bool   Settings::hasCodex() { return codexCookie().length() > 0; }

void Settings::updateClaudeCookie(const String& s) { prefs.putString("c_cookie", s); }
void Settings::updateCodexCookie(const String& s)  { prefs.putString("x_cookie", s); }

void Settings::clearAll() { prefs.clear(); }

}  // namespace usage
```

- [ ] **Step 3: Smoke test from `main.cpp`**

Add to top of `setup()` in `firmware/src/main.cpp`, before the renderer code:

```cpp
#include "settings.h"
static usage::Settings settings;

// Inside setup(), as the FIRST thing after Serial.begin():
settings.begin();
Serial.printf("[nvs] wifi=%s claude=%d codex=%d\n",
              settings.wifiSsid().c_str(),
              (int)settings.hasClaude(), (int)settings.hasCodex());
if (!settings.hasWifi()) {
  settings.setWifi("test-ssid", "test-pw");
  Serial.println("[nvs] wrote test wifi");
}
```

- [ ] **Step 4: Flash, observe, then revert the test writes**

```bash
pio run -e esp32dev -t upload && pio device monitor -e esp32dev
```

Expected first boot: `wifi=  claude=0 codex=0` then `wrote test wifi`. Second boot: `wifi=test-ssid claude=0 codex=0`. Then remove the test `setWifi` line (we don't want fake creds in NVS going into Task 10).

Wipe NVS for clean start:

```cpp
// temporarily add this to setup(), flash once, then remove
settings.clearAll();
Serial.println("[nvs] cleared");
```

Flash once with `clearAll()`, watch serial confirm, then remove that line and reflash.

- [ ] **Step 5: Commit**

```bash
git add firmware/src/settings.h firmware/src/settings.cpp firmware/src/main.cpp
git commit -m "feat(firmware): NVS settings wrapper"
```

---

## Task 10: `config_portal` module — SoftAP + captive HTML

Brings up an open AP `claude-monitor-XXXX` (last 4 of MAC). Serves a single HTML page; POST form writes to `Settings`, reboots into normal mode.

**Files:**
- Create: `firmware/src/config_portal.h`
- Create: `firmware/src/config_portal.cpp`
- Create: `firmware/data/portal.html`
- Modify: `firmware/platformio.ini` (add SPIFFS data upload)

- [ ] **Step 1: Add filesystem image config to `platformio.ini`**

Append to the `[env:esp32dev]` section:

```ini
board_build.filesystem = spiffs
```

- [ ] **Step 2: Write `firmware/data/portal.html`**

```html
<!doctype html>
<html><head><meta charset="utf-8"><title>Claude/Codex Monitor — Setup</title>
<meta name="viewport" content="width=device-width,initial-scale=1">
<style>
body{font-family:system-ui,sans-serif;max-width:520px;margin:1em auto;padding:0 1em;background:#111;color:#eee}
h1{font-size:1.2em}fieldset{border:1px solid #444;margin:1em 0;padding:1em}
label{display:block;margin:.5em 0 .2em}input,textarea{width:100%;background:#222;color:#eee;border:1px solid #444;padding:.4em;font-family:monospace;box-sizing:border-box}
textarea{min-height:6em}button{background:#37f;color:#fff;border:0;padding:.7em 1.4em;font-size:1em;border-radius:4px}
.note{color:#aaa;font-size:.85em}
</style></head>
<body>
<h1>Claude/Codex Usage Monitor</h1>
<form method="POST" action="/save">
  <fieldset><legend>WiFi</legend>
    <label>SSID</label><input name="ssid" required>
    <label>Password</label><input name="psk" type="password" required>
  </fieldset>
  <fieldset><legend>Claude</legend>
    <label>Cookie header value</label>
    <textarea name="claude_cookie" placeholder="sessionKey=...; lastActiveOrg=...; __cf_bm=..."></textarea>
    <p class="note">DevTools → Network → any <code>claude.ai/api/*</code> → Copy as cURL → paste the <code>-H 'cookie: ...'</code> value here.</p>
    <label>Organization UUID</label>
    <input name="claude_org" placeholder="e.g. 1234abcd-...">
  </fieldset>
  <fieldset><legend>Codex</legend>
    <label>Cookie header value</label>
    <textarea name="codex_cookie" placeholder="__Secure-next-auth.session-token=...; cf_clearance=..."></textarea>
  </fieldset>
  <button type="submit">Save and reboot</button>
</form>
</body></html>
```

- [ ] **Step 3: Upload filesystem image (so HTML is on flash)**

```bash
cd firmware
pio run -e esp32dev -t buildfs
pio run -e esp32dev -t uploadfs
```

Expected: `Wrote NNNN bytes to /spiffs ...`.

- [ ] **Step 4: Write `firmware/src/config_portal.h`**

```cpp
#pragma once
#include <Arduino.h>

namespace usage {

class Settings;

// Blocks forever (until reboot). Brings up SoftAP, serves portal,
// writes form submissions to settings, reboots on success.
void runConfigPortal(Settings& settings);

}  // namespace usage
```

- [ ] **Step 5: Write `firmware/src/config_portal.cpp`**

```cpp
#include "config_portal.h"
#include "settings.h"
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <DNSServer.h>
#include <SPIFFS.h>

namespace usage {

static AsyncWebServer server(80);
static DNSServer dns;

static String apName() {
  uint8_t mac[6]; WiFi.macAddress(mac);
  char buf[32]; snprintf(buf, sizeof(buf), "claude-monitor-%02X%02X", mac[4], mac[5]);
  return String(buf);
}

void runConfigPortal(Settings& settings) {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(apName().c_str());
  Serial.printf("[portal] AP %s ip=%s\n",
                apName().c_str(), WiFi.softAPIP().toString().c_str());

  SPIFFS.begin(true);
  dns.start(53, "*", WiFi.softAPIP());

  server.on("/", HTTP_GET, [](AsyncWebServerRequest* req) {
    req->send(SPIFFS, "/portal.html", "text/html");
  });
  // Captive-portal probes (Android/Apple/Win)
  auto redirect = [](AsyncWebServerRequest* req) {
    AsyncWebServerResponse* r = req->beginResponse(302, "text/plain", "");
    r->addHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
    req->send(r);
  };
  server.on("/generate_204", HTTP_GET, redirect);
  server.on("/hotspot-detect.html", HTTP_GET, redirect);
  server.on("/ncsi.txt", HTTP_GET, redirect);
  server.onNotFound(redirect);

  server.on("/save", HTTP_POST, [&settings](AsyncWebServerRequest* req) {
    if (!req->hasParam("ssid", true) || !req->hasParam("psk", true)) {
      req->send(400, "text/plain", "missing fields"); return;
    }
    settings.setWifi(req->getParam("ssid", true)->value(),
                     req->getParam("psk", true)->value());
    if (req->hasParam("claude_cookie", true)) {
      settings.setClaude(req->getParam("claude_cookie", true)->value(),
                         req->hasParam("claude_org", true)
                           ? req->getParam("claude_org", true)->value()
                           : String(""));
    }
    if (req->hasParam("codex_cookie", true)) {
      settings.setCodex(req->getParam("codex_cookie", true)->value());
    }
    req->send(200, "text/html",
              "<h1>Saved. Rebooting…</h1>");
    delay(800);
    ESP.restart();
  });

  server.begin();
  Serial.println("[portal] running; connect to the AP and open any URL");
  while (true) { dns.processNextRequest(); delay(10); }
}

}  // namespace usage
```

- [ ] **Step 6: Wire portal into `main.cpp`'s boot dispatch**

Replace `firmware/src/main.cpp` with:

```cpp
#include <Arduino.h>
#include <TFT_eSPI.h>
#include "snapshot.h"
#include "ui_format.h"
#include "ui_render.h"
#include "settings.h"
#include "config_portal.h"

using namespace usage;

static TFT_eSPI tft;
static Renderer renderer(tft);
static Settings settings;

void setup() {
  Serial.begin(115200);
  delay(500);
  settings.begin();
  renderer.begin();

  // Boot-time mode dispatch.
  // Config mode if: no WiFi creds OR no Claude/Codex cookies.
  // (Long-press-to-config is wired in Task 11.)
  if (!settings.hasWifi() || (!settings.hasClaude() && !settings.hasCodex())) {
    tft.setFreeFont(&FreeSansBold12pt7b);
    tft.drawString("CONFIG MODE", 30, 100);
    tft.setFreeFont(&FreeSans9pt7b);
    tft.drawString("Connect to AP:", 30, 140);
    tft.drawString("claude-monitor-...", 30, 165);
    runConfigPortal(settings);  // never returns
  }

  // Otherwise: skeleton normal mode (Task 11 wires WiFi/render loop).
  Serial.printf("[boot] normal mode  ssid=%s  claude=%d  codex=%d\n",
                settings.wifiSsid().c_str(),
                (int)settings.hasClaude(), (int)settings.hasCodex());
}

void loop() { delay(1000); }
```

- [ ] **Step 7: Flash, verify portal end-to-end**

```bash
pio run -e esp32dev -t upload && pio device monitor -e esp32dev
```

On a phone or laptop:
1. Connect to WiFi `claude-monitor-XXXX` (open, no password).
2. Open any URL — captive portal should redirect to the form.
3. Fill in real WiFi creds + Claude cookie + org UUID + Codex cookie.
4. Submit. ESP32 reboots.
5. Serial shows `[boot] normal mode  ssid=<your-ssid>  claude=1  codex=1`.

- [ ] **Step 8: Commit**

```bash
git add firmware/platformio.ini firmware/data/portal.html firmware/src/config_portal.h firmware/src/config_portal.cpp firmware/src/main.cpp
git commit -m "feat(firmware): config-mode SoftAP captive portal"
```

---

## Task 11: `net` module — HTTPS GET with cookie jar

Wraps `WiFiClientSecure` + `HTTPClient`. Reads cookies from `Settings`, sends them, captures `Set-Cookie`, persists updates. Detects Cloudflare challenge responses.

**Files:**
- Create: `firmware/src/net.h`
- Create: `firmware/src/net.cpp`

- [ ] **Step 1: Write `firmware/src/net.h`**

```cpp
#pragma once
#include <Arduino.h>

namespace usage {

enum class FetchOutcome : uint8_t {
  Ok = 0,
  BadAuth,            // 401/403 JSON
  BlockedByCloudflare,
  Unreachable,
};

struct FetchResult {
  FetchOutcome outcome;
  int          http_status = 0;
  String       body;
  String       merged_cookie;   // updated cookie blob to persist
};

FetchResult httpsGetWithCookies(const String& url,
                                const String& cookie,
                                const String& user_agent);

// Returns true once WiFi is connected (blocks up to timeout_ms).
bool ensureWifi(const String& ssid, const String& psk, uint32_t timeout_ms = 30000);

}  // namespace usage
```

- [ ] **Step 2: Write `firmware/src/net.cpp`**

```cpp
#include "net.h"
#include "cookies.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

namespace usage {

bool ensureWifi(const String& ssid, const String& psk, uint32_t timeout_ms) {
  if (WiFi.status() == WL_CONNECTED) return true;
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid.c_str(), psk.c_str());
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < timeout_ms) {
    delay(250);
  }
  return WiFi.status() == WL_CONNECTED;
}

static bool looksLikeCloudflareBlock(const String& body, const String& ct, int status) {
  if (status == 403) return true;
  if (ct.indexOf("text/html") >= 0 &&
      (body.indexOf("cf-chl") >= 0 || body.indexOf("Just a moment") >= 0 ||
       body.indexOf("Cloudflare") >= 0)) return true;
  return false;
}

FetchResult httpsGetWithCookies(const String& url, const String& cookie,
                                const String& user_agent) {
  FetchResult r{FetchOutcome::Unreachable};

  WiFiClientSecure client;
  client.setInsecure();          // see Task 7 note; CA-bundle pinning is future work
  client.setTimeout(15000);

  HTTPClient http;
  if (!http.begin(client, url)) return r;

  http.addHeader("Cookie", cookie);
  http.addHeader("User-Agent", user_agent);
  http.addHeader("Accept", "application/json");
  const char* hdrs[] = {"content-type", "cf-mitigated", "set-cookie"};
  http.collectHeaders(hdrs, 3);

  int status = http.GET();
  r.http_status = status;

  if (status <= 0) { http.end(); return r; }   // Unreachable

  String body = http.getString();
  String ct   = http.header("content-type");
  String cf   = http.header("cf-mitigated");
  String sc   = http.header("set-cookie");

  // Merge Set-Cookie into jar
  CookieJar jar;
  jar.parseHeader(cookie.c_str());
  if (sc.length()) jar.applySetCookie(sc.c_str());
  r.merged_cookie = jar.toHeader().c_str();

  if (cf.length() > 0 || looksLikeCloudflareBlock(body, ct, status)) {
    r.outcome = FetchOutcome::BlockedByCloudflare;
  } else if (status == 401 || status == 403) {
    r.outcome = FetchOutcome::BadAuth;
  } else if (status >= 200 && status < 300 && ct.indexOf("application/json") >= 0) {
    r.outcome = FetchOutcome::Ok;
    r.body = body;
  } else {
    r.outcome = FetchOutcome::Unreachable;
  }

  http.end();
  return r;
}

}  // namespace usage
```

- [ ] **Step 3: Smoke-test from `main.cpp` (temporary)**

Add to `setup()` after the config-mode branch:

```cpp
#include "net.h"
// ...
if (ensureWifi(settings.wifiSsid(), settings.wifiPassword())) {
  Serial.printf("[wifi] ip=%s\n", WiFi.localIP().toString().c_str());
  // Use the same Claude endpoint your spike used (read from secrets.h for now).
  #include "../secrets.h"
  auto r = httpsGetWithCookies(CLAUDE_ENDPOINT, settings.claudeCookie(),
                               CLAUDE_USER_AGENT);
  Serial.printf("[net] outcome=%d status=%d body[%u]\n",
                (int)r.outcome, r.http_status, r.body.length());
  Serial.println(r.body.substring(0, 600));
  if (r.outcome == FetchOutcome::Ok && r.merged_cookie.length()) {
    settings.updateClaudeCookie(r.merged_cookie);
  }
}
```

- [ ] **Step 4: Flash, verify**

```bash
pio run -e esp32dev -t upload && pio device monitor -e esp32dev
```

Expected: `outcome=0 status=200 body[...]` then a snippet of JSON.

- [ ] **Step 5: Remove the smoke test from `main.cpp`** (Tasks 12-14 wire `net` through the real fetchers)

- [ ] **Step 6: Commit**

```bash
git add firmware/src/net.h firmware/src/net.cpp firmware/src/main.cpp
git commit -m "feat(firmware): HTTPS GET with cookie jar and CF detection"
```

---

## Task 12: `claude_fetcher` module (TDD on native, fixture-driven)

Parses captured JSON into `SourceState`. **Field names below assume the canonical shape — if your `claude_usage.json` uses different names, change them in one place inside `parseClaudeJson` and update the test JSON to match.**

**Files:**
- Create: `firmware/src/claude_fetcher.h`
- Create: `firmware/src/claude_fetcher.cpp`
- Create: `firmware/test/test_claude_fetcher/test_claude_fetcher.cpp`

- [ ] **Step 1: Write failing test**

```cpp
#include <unity.h>
#include <string.h>
#include "claude_fetcher.h"

using namespace usage;

// Canonical assumed shape. If your real claude_usage.json fixture
// uses different field names, edit parseClaudeJson AND this string.
static const char* kSample = R"({
  "session": {
    "used_tokens": 152000,
    "limit_tokens": 200000,
    "resets_at": "2026-05-13T23:00:00Z"
  },
  "weekly": {
    "used_tokens": 1200000,
    "limit_tokens": 5000000,
    "resets_at": "2026-05-19T00:00:00Z"
  }
})";

void test_parses_session_fields(void) {
  SourceState st;
  TEST_ASSERT_TRUE(parseClaudeJson(kSample, st));
  TEST_ASSERT_TRUE(st.session.present);
  TEST_ASSERT_EQUAL_UINT32(152000, st.session.used);
  TEST_ASSERT_EQUAL_UINT32(200000, st.session.limit);
  TEST_ASSERT_EQUAL_STRING("tokens", st.session.unit);
  // 2026-05-13T23:00:00Z → 1747177200
  TEST_ASSERT_EQUAL_INT64(1747177200, st.session.resets_at);
}

void test_parses_weekly_fields(void) {
  SourceState st;
  TEST_ASSERT_TRUE(parseClaudeJson(kSample, st));
  TEST_ASSERT_TRUE(st.weekly.present);
  TEST_ASSERT_EQUAL_UINT32(1200000, st.weekly.used);
  TEST_ASSERT_EQUAL_UINT32(5000000, st.weekly.limit);
}

void test_missing_weekly_is_absent(void) {
  const char* j = R"({"session":{"used_tokens":1,"limit_tokens":2,"resets_at":"2026-01-01T00:00:00Z"}})";
  SourceState st;
  TEST_ASSERT_TRUE(parseClaudeJson(j, st));
  TEST_ASSERT_TRUE(st.session.present);
  TEST_ASSERT_FALSE(st.weekly.present);
}

void test_garbage_input_returns_false(void) {
  SourceState st;
  TEST_ASSERT_FALSE(parseClaudeJson("<html>...</html>", st));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_parses_session_fields);
  RUN_TEST(test_parses_weekly_fields);
  RUN_TEST(test_missing_weekly_is_absent);
  RUN_TEST(test_garbage_input_returns_false);
  return UNITY_END();
}
```

- [ ] **Step 2: Run, fail**

```bash
pio test -e native -f test_claude_fetcher
```

- [ ] **Step 3: Write `firmware/src/claude_fetcher.h`**

> Note: this header is included by native tests so it must NOT depend on
> `<Arduino.h>` or `String`. The .cpp can use whatever it likes.

```cpp
#pragma once
#include "snapshot.h"

namespace usage {

class Settings;

// Pure: parse a JSON body into st. Returns false on parse error.
// Native-testable.
bool parseClaudeJson(const char* body, SourceState& st);

// Hardware: build URL from org UUID, perform HTTPS GET, parse,
// persist cookie updates, set st.status according to outcome.
// On failure, st's data fields are preserved; only st.status changes.
void fetchClaude(Settings& settings, const char* user_agent, SourceState& st);

}  // namespace usage
```

- [ ] **Step 4: Write `firmware/src/claude_fetcher.cpp`**

> The Arduino-dependent block (`fetchClaude`) is guarded by `#ifndef UNIT_TEST`
> so the native test env can compile this TU for the pure parser.
> `parseIso8601` will be moved to a shared header in Task 13 Step 4.

```cpp
#include "claude_fetcher.h"
#include <ArduinoJson.h>
#include <time.h>
#include <stdio.h>

#ifndef UNIT_TEST
#include <Arduino.h>
#include "settings.h"
#include "net.h"
#endif

namespace usage {

static int64_t parseIso8601(const char* s) {
  if (!s) return 0;
  struct tm t{};
  if (sscanf(s, "%d-%d-%dT%d:%d:%dZ",
             &t.tm_year, &t.tm_mon, &t.tm_mday,
             &t.tm_hour, &t.tm_min, &t.tm_sec) != 6) return 0;
  t.tm_year -= 1900; t.tm_mon -= 1;
  return (int64_t)timegm(&t);
}

bool parseClaudeJson(const char* body, SourceState& st) {
  JsonDocument doc;
  if (deserializeJson(doc, body)) return false;
  if (!doc["session"].is<JsonObject>()) return false;

  JsonObject ses = doc["session"];
  st.session.used  = ses["used_tokens"].as<uint32_t>();
  st.session.limit = ses["limit_tokens"].as<uint32_t>();
  strncpy(st.session.unit, "tokens", sizeof(st.session.unit));
  st.session.resets_at = parseIso8601(ses["resets_at"].as<const char*>());
  st.session.present = st.session.limit > 0;

  if (doc["weekly"].is<JsonObject>()) {
    JsonObject wk = doc["weekly"];
    st.weekly.used  = wk["used_tokens"].as<uint32_t>();
    st.weekly.limit = wk["limit_tokens"].as<uint32_t>();
    strncpy(st.weekly.unit, "M-tokens", sizeof(st.weekly.unit));
    st.weekly.resets_at = parseIso8601(wk["resets_at"].as<const char*>());
    st.weekly.present = st.weekly.limit > 0;
  } else {
    st.weekly.present = false;
  }
  return true;
}

#ifndef UNIT_TEST
void fetchClaude(Settings& settings, const char* user_agent, SourceState& st) {
  String org = settings.claudeOrg();
  if (org.length() == 0) { st.status = Status::STALE_AUTH; return; }

  // NOTE: replace the path segment below with the exact one in
  // firmware/docs/endpoints.md (captured from devtools).
  String url = "https://claude.ai/api/organizations/" + org + "/usage";

  FetchResult r = httpsGetWithCookies(url, settings.claudeCookie(), String(user_agent));
  switch (r.outcome) {
    case FetchOutcome::Ok:
      if (parseClaudeJson(r.body.c_str(), st)) {
        st.status = Status::OK;
        st.last_success_at = time(nullptr);
        if (r.merged_cookie.length()) settings.updateClaudeCookie(r.merged_cookie);
      } else {
        st.status = Status::UNREACHABLE;
      }
      break;
    case FetchOutcome::BadAuth:             st.status = Status::STALE_AUTH; break;
    case FetchOutcome::BlockedByCloudflare: st.status = Status::BLOCKED_BY_CLOUDFLARE; break;
    case FetchOutcome::Unreachable:         st.status = Status::UNREACHABLE; break;
  }
}
#endif  // !UNIT_TEST

}  // namespace usage
```

> `timegm` is non-standard but available on ESP-IDF/newlib. On the `native` env (glibc) it's also available. If your toolchain lacks it, replace with `mktime` plus `_timezone` correction.

- [ ] **Step 5: Run tests, pass**

```bash
pio test -e native -f test_claude_fetcher
```

Expected: `4 Tests 0 Failures 0 Ignored`. If the field names in your captured `firmware/test/fixtures/claude_usage.json` differ, update `parseClaudeJson` and the inline `kSample` string together — they must match.

- [ ] **Step 6: Commit**

```bash
git add firmware/src/claude_fetcher.h firmware/src/claude_fetcher.cpp firmware/test/test_claude_fetcher/test_claude_fetcher.cpp
git commit -m "feat(firmware): claude fetcher (parse + HTTPS) with native tests"
```

---

## Task 13: `codex_fetcher` module

Symmetric to Task 12.

**Files:**
- Create: `firmware/src/codex_fetcher.h`
- Create: `firmware/src/codex_fetcher.cpp`
- Create: `firmware/test/test_codex_fetcher/test_codex_fetcher.cpp`

- [ ] **Step 1: Write failing test**

```cpp
#include <unity.h>
#include <string.h>
#include "codex_fetcher.h"

using namespace usage;

static const char* kSample = R"({
  "session": {
    "messages_used": 42,
    "messages_limit": 150,
    "resets_at": "2026-05-14T01:00:00Z"
  }
})";

void test_parses_session(void) {
  SourceState st;
  TEST_ASSERT_TRUE(parseCodexJson(kSample, st));
  TEST_ASSERT_TRUE(st.session.present);
  TEST_ASSERT_EQUAL_UINT32(42,  st.session.used);
  TEST_ASSERT_EQUAL_UINT32(150, st.session.limit);
  TEST_ASSERT_EQUAL_STRING("messages", st.session.unit);
}

void test_garbage_returns_false(void) {
  SourceState st;
  TEST_ASSERT_FALSE(parseCodexJson("not json", st));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_parses_session);
  RUN_TEST(test_garbage_returns_false);
  return UNITY_END();
}
```

- [ ] **Step 2: Run, fail**

```bash
pio test -e native -f test_codex_fetcher
```

- [ ] **Step 3: Write `firmware/src/codex_fetcher.h`**

> Same Arduino-free header constraint as Task 12.

```cpp
#pragma once
#include "snapshot.h"

namespace usage {

class Settings;

bool parseCodexJson(const char* body, SourceState& st);
void fetchCodex(Settings& settings, const char* user_agent, SourceState& st);

}  // namespace usage
```

- [ ] **Step 4: Extract `parseIso8601` to a shared header**

Both fetchers need ISO-8601 parsing. Lift it out of `claude_fetcher.cpp`
before writing `codex_fetcher.cpp` so the two can share one definition.

Create `firmware/src/time_iso.h`:

```cpp
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <time.h>

namespace usage {

inline int64_t parseIso8601(const char* s) {
  if (!s) return 0;
  struct tm t{};
  if (sscanf(s, "%d-%d-%dT%d:%d:%dZ",
             &t.tm_year, &t.tm_mon, &t.tm_mday,
             &t.tm_hour, &t.tm_min, &t.tm_sec) != 6) return 0;
  t.tm_year -= 1900; t.tm_mon -= 1;
  return (int64_t)timegm(&t);
}

}  // namespace usage
```

Now edit `firmware/src/claude_fetcher.cpp`:

1. Add `#include "time_iso.h"` near the other includes.
2. Delete the local `static int64_t parseIso8601(const char* s) { ... }`
   definition.

> `timegm` is non-standard but available on ESP-IDF/newlib *and* on glibc
> (PlatformIO's `native` toolchain). If yours lacks it, replace with
> `mktime` plus a `_timezone` correction.

Re-run the Claude tests to verify the refactor didn't break anything:

```bash
pio test -e native -f test_claude_fetcher
```

Expected: same `4 Tests 0 Failures 0 Ignored` as before.

- [ ] **Step 5: Write `firmware/src/codex_fetcher.cpp`**

> Same `#ifndef UNIT_TEST` guard pattern as `claude_fetcher.cpp`.

```cpp
#include "codex_fetcher.h"
#include "time_iso.h"
#include <ArduinoJson.h>

#ifndef UNIT_TEST
#include <Arduino.h>
#include "settings.h"
#include "net.h"
#endif

namespace usage {

bool parseCodexJson(const char* body, SourceState& st) {
  JsonDocument doc;
  if (deserializeJson(doc, body)) return false;
  if (!doc["session"].is<JsonObject>()) return false;

  JsonObject ses = doc["session"];
  st.session.used  = ses["messages_used"].as<uint32_t>();
  st.session.limit = ses["messages_limit"].as<uint32_t>();
  strncpy(st.session.unit, "messages", sizeof(st.session.unit));
  st.session.resets_at = parseIso8601(ses["resets_at"].as<const char*>());
  st.session.present = st.session.limit > 0;
  st.weekly.present = false;
  return true;
}

#ifndef UNIT_TEST
void fetchCodex(Settings& settings, const char* user_agent, SourceState& st) {
  // NOTE: replace this URL with the exact path captured in endpoints.md.
  const char* url = "https://chatgpt.com/backend-api/codex/usage";

  FetchResult r = httpsGetWithCookies(String(url), settings.codexCookie(), String(user_agent));
  switch (r.outcome) {
    case FetchOutcome::Ok:
      if (parseCodexJson(r.body.c_str(), st)) {
        st.status = Status::OK;
        st.last_success_at = time(nullptr);
        if (r.merged_cookie.length()) settings.updateCodexCookie(r.merged_cookie);
      } else {
        st.status = Status::UNREACHABLE;
      }
      break;
    case FetchOutcome::BadAuth:             st.status = Status::STALE_AUTH; break;
    case FetchOutcome::BlockedByCloudflare: st.status = Status::BLOCKED_BY_CLOUDFLARE; break;
    case FetchOutcome::Unreachable:         st.status = Status::UNREACHABLE; break;
  }
}
#endif  // !UNIT_TEST

}  // namespace usage
```

- [ ] **Step 6: Run all native tests, pass**

```bash
pio test -e native
```

Expected: every test file passes. Total count = 5 files × their tests.

- [ ] **Step 7: Commit**

```bash
git add firmware/src/codex_fetcher.h firmware/src/codex_fetcher.cpp firmware/src/claude_fetcher.cpp firmware/src/time_iso.h firmware/test/test_codex_fetcher/test_codex_fetcher.cpp
git commit -m "feat(firmware): codex fetcher + shared ISO8601 parser"
```

---

## Task 14: Sync loop + render loop in `main.cpp`

Wire it all together. WiFi → time sync → periodic fetch → render at 1 Hz → button cycles screens.

**Files:**
- Modify: `firmware/src/main.cpp`

- [ ] **Step 1: Rewrite `firmware/src/main.cpp`**

```cpp
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <time.h>

#include "snapshot.h"
#include "settings.h"
#include "config_portal.h"
#include "net.h"
#include "claude_fetcher.h"
#include "codex_fetcher.h"
#include "ui_format.h"
#include "ui_render.h"
#include "ui_state.h"
#include "button.h"

using namespace usage;

static TFT_eSPI    tft;
static Renderer    renderer(tft);
static Settings    settings;
static UiState     ui_state;
static ButtonFSM   button_fsm;
static UsageSnapshot snap;

// Chromium-on-Linux UA. Cloudflare sometimes cares about realistic strings.
static const char* kUserAgent =
  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
  "(KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36";

static constexpr uint32_t kSyncIntervalMs = 30000;
static constexpr uint32_t kRenderIntervalMs = 1000;
static constexpr int kButtonPin = 0;   // BOOT button

static uint32_t last_sync_ms = 0;
static uint32_t last_render_ms = 0;

static void showBootMessage(const char* title, const char* sub) {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setFreeFont(&FreeSansBold12pt7b);
  tft.drawString(title, 20, 100);
  tft.setFreeFont(&FreeSans9pt7b);
  tft.drawString(sub, 20, 140);
}

static void enterConfigMode() {
  showBootMessage("CONFIG MODE", "Connect to AP claude-monitor-...");
  runConfigPortal(settings);  // never returns
}

static void syncOnce() {
  if (settings.hasClaude()) fetchClaude(settings, kUserAgent, snap.claude);
  if (settings.hasCodex())  fetchCodex (settings, kUserAgent, snap.codex);
  Serial.printf("[sync] claude=%d codex=%d  free=%u\n",
                (int)snap.claude.status, (int)snap.codex.status,
                (unsigned)ESP.getFreeHeap());
}

static void renderOnce() {
  int64_t now = time(nullptr);
  RenderModel m = formatRender(snap, ui_state.screen(), now);

  time_t t = (time_t)now; struct tm lt; localtime_r(&t, &lt);
  snprintf(m.clock, sizeof(m.clock), "%02d:%02d", lt.tm_hour, lt.tm_min);
  m.wifi_rssi = WiFi.RSSI();

  if (m.screen == Screen::Diagnostics) {
    snprintf(m.diag_ip,  sizeof(m.diag_ip),  "%s", WiFi.localIP().toString().c_str());
    snprintf(m.diag_ssid,sizeof(m.diag_ssid),"%s", settings.wifiSsid().c_str());
    m.diag_free_heap = (int)ESP.getFreeHeap();
    m.diag_uptime_s  = millis() / 1000;
    snprintf(m.diag_cookie_age, sizeof(m.diag_cookie_age), "—");
    const char* claude_s = nullptr; const char* codex_s = nullptr;
    switch (snap.claude.status) {
      case Status::OK: claude_s = "ok"; break;
      case Status::STALE_AUTH: claude_s = "stale-auth"; break;
      case Status::BLOCKED_BY_CLOUDFLARE: claude_s = "cf-blocked"; break;
      case Status::UNREACHABLE: claude_s = "unreachable"; break;
      case Status::NEVER_SYNCED: claude_s = "never"; break;
    }
    switch (snap.codex.status) {
      case Status::OK: codex_s = "ok"; break;
      case Status::STALE_AUTH: codex_s = "stale-auth"; break;
      case Status::BLOCKED_BY_CLOUDFLARE: codex_s = "cf-blocked"; break;
      case Status::UNREACHABLE: codex_s = "unreachable"; break;
      case Status::NEVER_SYNCED: codex_s = "never"; break;
    }
    snprintf(m.diag_claude_status, sizeof(m.diag_claude_status), "%s", claude_s);
    snprintf(m.diag_codex_status,  sizeof(m.diag_codex_status),  "%s", codex_s);
  }

  renderer.draw(m);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(kButtonPin, INPUT_PULLUP);
  settings.begin();
  renderer.begin();

  if (!settings.hasWifi()) { enterConfigMode(); return; }

  showBootMessage("CONNECTING", settings.wifiSsid().c_str());
  if (!ensureWifi(settings.wifiSsid(), settings.wifiPassword())) {
    showBootMessage("WIFI FAILED", "long-press BOOT for config");
    delay(5000);
    enterConfigMode();
  }

  configTzTime("UTC0", "pool.ntp.org", "time.google.com");
  MDNS.begin("claude-monitor");

  syncOnce();
  last_sync_ms = millis();
  last_render_ms = millis();
}

void loop() {
  // Button: BOOT is active-low.
  ButtonEvent ev = button_fsm.update(digitalRead(kButtonPin) == LOW, millis());
  ui_state.apply(ev);
  if (ui_state.consumeConfigRequest()) enterConfigMode();

  if (millis() - last_sync_ms >= kSyncIntervalMs) {
    last_sync_ms = millis();
    syncOnce();
  }
  if (millis() - last_render_ms >= kRenderIntervalMs) {
    last_render_ms = millis();
    renderOnce();
  }
  delay(5);
}
```

- [ ] **Step 2: Flash, end-to-end test**

```bash
cd firmware
pio run -e esp32dev -t upload && pio device monitor -e esp32dev
```

Expected:
- Boot screen "CONNECTING <ssid>" briefly, then summary screen.
- Within 30 s, green dots appear next to Claude and Codex, panels populate with live numbers.
- Serial: `[sync] claude=1 codex=1 free=...` every 30 s.
- Short-press BOOT cycles screens.
- Long-press (≥ 5 s) reboots into config mode (verify with a phone reconnect to AP).

- [ ] **Step 3: Commit**

```bash
git add firmware/src/main.cpp
git commit -m "feat(firmware): wire sync + render + button loops"
```

---

## Task 15: Documentation and wiring

**Files:**
- Create: `README.md`
- Modify: `firmware/docs/endpoints.md` (final cleanup)

- [ ] **Step 1: Write `README.md`**

```markdown
# ESP32 Claude/Codex Usage Monitor

A standalone desk gadget that polls `claude.ai` and `chatgpt.com` directly
over WiFi and shows current session usage on a 240×320 ILI9341 TFT.

## Hardware

- ESP32 dev board (any variant; ESP32-S3 preferred for TLS heap headroom)
- ILI9341 240×320 SPI TFT
- USB-C / micro-USB cable

Default pin map (override in `firmware/platformio.ini` if your wiring differs):

| TFT pin | ESP32 GPIO |
|---|---|
| MISO | 19 |
| MOSI | 23 |
| SCLK | 18 |
| CS   | 15 |
| DC   | 2  |
| RST  | 4  |
| VCC  | 3V3 |
| GND  | GND |
| LED  | 3V3 (or PWM-capable GPIO if you want brightness control) |

## Build

```
pip install --user platformio
cd firmware
pio run -e esp32dev -t upload
pio run -e esp32dev -t uploadfs   # captive-portal HTML
pio device monitor -e esp32dev
```

## First-time setup

1. Flash the firmware. On first boot the screen shows "CONFIG MODE".
2. On your phone, join the open WiFi `claude-monitor-XXXX`.
3. Browser opens captive portal automatically; enter:
   - WiFi SSID + password.
   - Claude cookie blob: in your browser at `claude.ai/settings/usage`,
     DevTools → Network → any `claude.ai/api/*` request → Copy as cURL →
     paste the `-H 'cookie: ...'` value.
   - Claude org UUID: visible in the API URL path.
   - Codex cookie blob: same drill at `chatgpt.com/codex/cloud/settings/analytics`.
4. Submit. Device reboots, connects to WiFi, syncs within 30 s.

## Operation

- **Short-press BOOT:** cycle Summary → Claude detail → Codex detail → Diagnostics.
- **Long-press BOOT (≥ 5 s):** reboot into config mode.
- Status dots: green = live, yellow = drifting, orange = re-paste cookies,
  red = blocked / unreachable, gray = never synced.

## When it stops working

Most failures are cookie expiry — you logged out, password changed, or
"sign out everywhere" was used. Re-capture cookies via config mode.

If status is **red / blocked**, Cloudflare changed its policy and is now
serving challenges. See `docs/superpowers/specs/2026-05-13-esp32-usage-monitor-design.md`
section "R1" for next steps.

## Architecture

See `docs/superpowers/specs/2026-05-13-esp32-usage-monitor-design.md`.
```

- [ ] **Step 2: Final pass on `firmware/docs/endpoints.md`**

Verify the URLs match what `claude_fetcher.cpp` and `codex_fetcher.cpp`
actually use. If they differ, update the production code paths to match
what you captured.

- [ ] **Step 3: Commit**

```bash
git add README.md firmware/docs/endpoints.md
git commit -m "docs: README and finalized endpoints contract"
```

---

## Task 16: Final verification pass

- [ ] **Step 1: Run all native tests**

```bash
cd firmware
pio test -e native
```

Expected: every test passes.

- [ ] **Step 2: Clean build**

```bash
pio run -e esp32dev -t clean
pio run -e esp32dev
```

Expected: builds without warnings (or only library-internal warnings).

- [ ] **Step 3: Wipe NVS and re-do first-time setup**

Add `settings.clearAll();` to `setup()`, flash, watch serial confirm it cleared, then remove the line and reflash. Walk through the config portal end-to-end as a "fresh user".

- [ ] **Step 4: Leave the device running for 1 hour**

Confirm:
- Both panels stay green.
- Clock keeps time.
- Numbers update at every sync cycle.
- Free heap on diagnostics screen is stable (no slow leak).
- Cookies still working after `__cf_bm` refresh window (~30 min).

- [ ] **Step 5: Commit any final touches**

If the long-soak surfaced a heap leak, a string-buffer overflow, or a cookie
re-merge bug, fix and commit. Otherwise no commit needed.

---

## Done definition (matches spec)

- Device boots into config mode on first flash. ✅ Task 10
- User pastes WiFi + Claude/Codex cookies + Claude org UUID via phone or laptop on the AP. ✅ Task 10
- Device reboots, connects to WiFi, and within 60 s shows live Claude and Codex usage with green status dots. ✅ Tasks 11–14
- Holding BOOT 5 s returns to config mode without losing other settings. ✅ Tasks 5, 14
- Diagnostics screen shows enough information to debug a failure without reflashing. ✅ Tasks 7, 8, 14
