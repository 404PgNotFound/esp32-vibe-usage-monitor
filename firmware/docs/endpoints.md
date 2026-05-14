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
  plus other Firefox-set chatgpt.com cookies (send the whole jar).
- **Bearer token:** required. Obtain by `GET https://chatgpt.com/api/auth/session`
  with the same cookies — response `.accessToken` is the bearer that
  `/backend-api/codex/usage` requires. Token lives ~60 min; refresh by
  re-hitting `/api/auth/session` (cookie-authenticated).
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

> **The bearer-token refresh dance is firmware-side complexity Claude doesn't
> have.** Plan accordingly: every sync cycle, the Codex fetcher hits
> `/api/auth/session` first to get a fresh bearer, then calls
> `/backend-api/codex/usage`. Two HTTPS round-trips per sync. Or cache the
> bearer for ~50 min between refreshes.

---

## Spike result (2026-05-13)

Tested from host PC via `tools/probe_endpoints.py` (curl_cffi, Chrome 124
impersonation):

- Status: 200 for both endpoints
- Verdict: PASS (from host PC with Chrome TLS fingerprint)
- Notes: ESP32 mbedTLS fingerprint is different — Task 2 (M0 spike on real
  device) is what actually clears the architecture decision.
