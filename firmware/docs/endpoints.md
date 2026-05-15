# Upstream endpoints — frozen contract

> Captured 2026-05-13 via `tools/probe_endpoints.py` using Firefox session
> cookies + curl_cffi Chrome impersonation. Re-capture if the device starts
> returning `schema mismatch`.

## Claude

- **URL:** `https://claude.ai/api/organizations/<ORG_UUID>/usage`
- **Method:** `GET`
- **Required cookies:** `sessionKey`, `lastActiveOrg`, `cf_clearance`, `__cf_bm` (plus all other Firefox-set claude.ai cookies; safest to send the whole jar)
- **Required headers:**
  - `User-Agent: Mozilla/5.0 (X11; Linux x86_64; rv:135.0) Gecko/20100101 Firefox/135.0` (any plausible browser UA)
  - `Accept: application/json`
  - `Referer: https://claude.ai/settings/usage`

- **`ORG_UUID`:** must be the user's **Claude Max** (chat) org, not their
  console / API-evaluation org. The two orgs have different `rate_limit_tier`
  values. Discover from `/api/bootstrap`:

  ```
  GET https://claude.ai/api/bootstrap
  → account.memberships[].organization.{uuid, rate_limit_tier}
  ```

  Pick the membership whose `rate_limit_tier` contains `claude_max` /
  `claude_pro` / a non-`auto_api_evaluation` value. (For this account the
  Claude Max org is `d35e8f5e-c453-49d7-bed5-2a045f2d38cc`; the user's
  config-portal step pastes the right one.)

### Response shape

```json
{
  "five_hour":           {"utilization": 16.0, "resets_at": "2026-05-14T05:20:00.416745+00:00"},
  "seven_day":           {"utilization": 14.0, "resets_at": "2026-05-18T04:00:00.416763+00:00"},
  "seven_day_oauth_apps": null,
  "seven_day_opus":       null,
  "seven_day_sonnet":    {"utilization":  4.0, "resets_at": "2026-05-18T04:00:00.416770+00:00"},
  "seven_day_cowork":     null,
  "seven_day_omelette":  {"utilization":  0.0, "resets_at": null},
  "extra_usage": {"is_enabled": false, ...}
}
```

### Firmware mapping

- `five_hour.utilization`  (float 0–100) → `SourceState.session.utilization_percent` (uint8)
- `five_hour.resets_at`    (ISO 8601)    → `SourceState.session.resets_at` (unix seconds)
- `seven_day.utilization`  (float 0–100) → `SourceState.weekly.utilization_percent`
- `seven_day.resets_at`    (ISO 8601)    → `SourceState.weekly.resets_at`

Sub-windows (`seven_day_opus`, `seven_day_sonnet`, ...) are ignored in v1.

> **Note: the API does not expose raw token counts.** Only utilization
> percent and reset times. Display accordingly.

---

## Codex

- **URL:** `https://chatgpt.com/backend-api/codex/usage`
- **Method:** `GET`
- **Required cookies:** `__Secure-next-auth.session-token.0`,
  `__Secure-next-auth.session-token.1`, `cf_clearance`, `__cf_bm`, `_puid`,
  and `_cfuvid`. `tools/build_secrets.py` intentionally emits this minimal
  verified set to keep device storage small.
- **Bearer token:** required. Obtain by `GET https://chatgpt.com/api/auth/session`
  with the same cookies — response `.accessToken` is the bearer that
  `/backend-api/codex/usage` requires. Token lives about 60 minutes.
- **Required headers:**
  - `Authorization: Bearer <accessToken>`
  - `User-Agent: Mozilla/5.0 ...`
  - `Accept: application/json`

### Response shape (relevant subset)

```json
{
  "plan_type": "prolite",
  "rate_limit": {
    "allowed": true,
    "limit_reached": false,
    "primary_window":   {"used_percent": 0,  "limit_window_seconds": 18000,  "reset_after_seconds": 18000,  "reset_at": 1778738837},
    "secondary_window": {"used_percent": 14, "limit_window_seconds": 604800, "reset_after_seconds": 430753, "reset_at": 1779151590}
  },
  "code_review_rate_limit": null,
  "additional_rate_limits": [
    {"limit_name": "GPT-5.3-Codex-Spark", "metered_feature": "codex_bengalfox",
     "rate_limit": {"primary_window": {...}, "secondary_window": {...}}}
  ],
  "credits": {...},
  "spend_control": {...}
}
```

### Firmware mapping

- `rate_limit.primary_window.used_percent`   (int 0–100)        → `SourceState.session.utilization_percent`
- `rate_limit.primary_window.reset_at`       (unix epoch sec)   → `SourceState.session.resets_at`
- `rate_limit.secondary_window.used_percent` (int 0–100)        → `SourceState.weekly.utilization_percent`
- `rate_limit.secondary_window.reset_at`     (unix epoch sec)   → `SourceState.weekly.resets_at`

`plan_type` and `additional_rate_limits` ignored in v1.

> **Refresh model:** The ESP32 does not call `/api/auth/session`.
> That endpoint returned truncated bodies on-device during testing. The host
> refreshes Firefox cookies and the Codex bearer with `tools/build_secrets.py`,
> then sends them over USB serial with `tools/push_serial.py`.

---

## Spike result — host PC (2026-05-13)

Tested from host PC via `tools/probe_endpoints.py` (curl_cffi, Chrome 124
impersonation):

- Status: 200 for both endpoints
- Verdict: PASS (from host PC with Chrome TLS fingerprint)
- Notes: ESP32 mbedTLS fingerprint is different — Task 2 (M0 spike on real
  device) is what actually clears the architecture decision.

---

## Spike result — ESP32 device (Task 2, 2026-05-13)

Tested on real ESP32-D0WD-V3 (rev 3.1) via Milestone 0 spike firmware
(`WiFiClientSecure::setInsecure()`, mbedTLS, no cert pinning).
Three consecutive probe cycles confirmed identical results.

### Results

| Endpoint | Status | `content-type`       | `cf-mitigated` | Body starts with |
|----------|--------|----------------------|----------------|-----------------|
| Claude   | 200    | `application/json`   | *(empty)*      | `{`             |
| Codex    | 200    | `application/json`   | *(empty)*      | `{`             |

### Verdicts

- **CLAUDE: PASS**
- **CODEX: PASS**

### Heap observations (3 cycles)

| Probe  | heap_before (bytes) | heap_after (bytes) | delta used |
|--------|---------------------|--------------------|------------|
| CLAUDE | 247352–248896       | 202036–202484      | ~46 KB     |
| CODEX  | 246624–247204       | 192044–192496      | ~55 KB     |

- **Heap min observed: 192,044 bytes** (after CODEX probe)
- Heap stays well above the 30 KB danger threshold (R3 did not materialize)
- Total heap consumed across one full cycle (both probes): ~57 KB below boot free

### Boot output (verbatim, first full cycle)

```
[boot] cloudflare spike
[wifi] connecting to <ssid> .
[wifi] OK  ip=192.168.100.211 rssi=-45

[CLAUDE] heap_before=248896
[CLAUDE] status=200  content-type=application/json  cf-mitigated=
[CLAUDE] body[578]:
{"five_hour":{"utilization":19.0,"resets_at":"2026-05-14T05:20:00.926206+00:00"},...}
[CLAUDE] heap_after=202484

[CODEX] heap_before=247204
[CODEX] status=200  content-type=application/json  cf-mitigated=
[CODEX] set-cookie=_cfuvid=Doa4LN5I0TjdJk7H87WZS69MKXjapGRQ4dZxLYhkbjk-...
[CODEX] body[1566]:
{"user_id":"user-3xdWKFtjU7Djs9lhY8yHcEwy","plan_type":"prolite","rate_limit":{...}}
[CODEX] heap_after=192496

===== VERDICT  CLAUDE: PASS  CODEX: PASS =====
```

### Additional notes

- Cloudflare did NOT challenge either request from ESP32 mbedTLS (no `cf-mitigated`
  header, no HTML body). The `cf_clearance` + `sessionKey`/session-token cookies
  in the cookie jar appear sufficient for Cloudflare to pass the device through.
- Codex response returned a refreshed `_cfuvid` cookie in `set-cookie` — this is
  normal CF bot-management behavior and does not indicate a block.
- The bearer token in `CODEX_BEARER` is a short-lived JWT (~60 min). It is
  refreshed host-side and pushed over USB serial.
- Cookie blobs are large enough that firmware stores them in SPIFFS files
  rather than NVS. NVS is retained for WiFi, Claude org, and legacy fallback.

### Architecture decision

**PROCEED** — both endpoints pass from ESP32 mbedTLS without Cloudflare
mitigation. The native HTTPS approach (Task 11) is viable. No TLS fingerprinting
workaround required.

---

## Device Credential Storage

Large values are stored in SPIFFS:

- Claude cookie header: `/c_cookie.txt`
- Codex cookie header: `/x_cookie.txt`
- Codex bearer: `/x_bearer.txt`

Small values remain in NVS:

- WiFi SSID/password
- Claude organization UUID

Legacy NVS chunked credential reads remain as a fallback so older flashed
devices can migrate forward.

## USB Serial Refresh Protocol

`tools/push_serial.py` opens the USB serial port, regenerates `firmware/secrets.h`
with the project venv, and sends credentials in acknowledged chunks:

```text
@usage:begin
@usage:clear_codex
@usage:start codex_bearer
@usage:part=<160-byte payload>
...
@usage:commit codex_bearer
@usage:start codex_cookie
...
@usage:end
```

Expected final acknowledgement:

```text
@usage:ok codex_cookie=<full length> codex_bearer=<full length> claude_cookie=<full length> claude_org=36
```

Opening serial resets this board through the USB-UART auto-reset circuit. The
firmware waits briefly during boot and pauses normal sync while a serial refresh
is active.
