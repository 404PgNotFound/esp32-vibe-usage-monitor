#!/usr/bin/env python3
"""
Probe claude.ai and chatgpt.com for the XHR endpoints behind their
usage/analytics pages. Uses Firefox session cookies + curl_cffi TLS
impersonation so Cloudflare doesn't slap us.

Output: prints discovered URLs + response shapes; saves bodies to
firmware/test/fixtures/*.json on success.
"""
import json
import os
import sys
import re
from pathlib import Path

import browser_cookie3
from curl_cffi import requests

ROOT = Path(__file__).resolve().parents[1]
FIX  = ROOT / "firmware" / "test" / "fixtures"
FIX.mkdir(parents=True, exist_ok=True)


def load_jar(domain):
    return browser_cookie3.firefox(domain_name=domain)


def fmt_response(r):
    ct = r.headers.get("content-type", "")
    body = r.text or ""
    snippet = body[:300].replace("\n", " ")
    return f"{r.status_code} {ct[:40]:<40} [{len(body):>6}B] {snippet}"


def probe(label, url, jar, impersonate="chrome124", extra_headers=None):
    headers = {
        "Accept": "application/json, text/plain, */*",
        "Accept-Language": "en-US,en;q=0.9",
        "Referer": url.split("/api/")[0] + "/",
    }
    if extra_headers:
        headers.update(extra_headers)
    try:
        r = requests.get(url, cookies=jar, headers=headers,
                         impersonate=impersonate, timeout=20)
    except Exception as e:
        print(f"  [{label}] ERROR: {e}")
        return None
    print(f"  [{label}] {fmt_response(r)}")
    return r


def probe_claude():
    print("\n=== claude.ai ===")
    jar = load_jar("claude.ai")
    # Discovery: bootstrap usually returns org list + user info.
    r = probe("bootstrap", "https://claude.ai/api/bootstrap", jar)
    org_uuid = None
    if r is not None and r.status_code == 200 and "json" in r.headers.get("content-type", ""):
        try:
            data = r.json()
            (FIX / "claude_bootstrap.json").write_text(json.dumps(data, indent=2))
            # Pull org UUID
            orgs = data.get("account", {}).get("memberships") or data.get("memberships") or []
            if orgs:
                org_uuid = (orgs[0].get("organization") or {}).get("uuid") or orgs[0].get("uuid")
        except Exception as e:
            print(f"  bootstrap parse error: {e}")
    if not org_uuid:
        # Fall back to /api/organizations
        r = probe("orgs", "https://claude.ai/api/organizations", jar)
        if r is not None and r.status_code == 200:
            try:
                arr = r.json()
                if isinstance(arr, list) and arr:
                    org_uuid = arr[0].get("uuid")
            except Exception:
                pass
    print(f"  -> org UUID: {org_uuid}")
    if not org_uuid:
        print("  (no org uuid; stopping claude probes)")
        return None
    base = f"https://claude.ai/api/organizations/{org_uuid}"
    candidates = [
        ("usage",                 f"{base}/usage"),
        ("usage_limit",           f"{base}/usage_limit"),
        ("usage_limits",          f"{base}/usage_limits"),
        ("rate_limit_status",     f"{base}/rate_limit_status"),
        ("billing/usage",         f"{base}/billing/usage"),
        ("settings_usage",        f"{base}/settings/usage"),
        ("plan_usage",            f"{base}/plan_usage"),
        ("usage_summary",         f"{base}/usage_summary"),
        ("messages_used",         f"{base}/messages_used"),
        ("chat_messages_used",    f"{base}/chat_messages_used"),
    ]
    found = []
    for label, url in candidates:
        r = probe(label, url, jar)
        if r and r.status_code == 200 and "json" in r.headers.get("content-type", ""):
            (FIX / f"claude_probe_{label.replace('/', '_')}.json").write_text(r.text)
            found.append((label, url, r))
    return found


def probe_codex():
    print("\n=== chatgpt.com (Codex) ===")
    jar = load_jar("chatgpt.com")
    # Get bearer access token via next-auth session endpoint.
    sess = probe("auth_session", "https://chatgpt.com/api/auth/session", jar)
    access_token = None
    if sess and sess.status_code == 200:
        try:
            access_token = sess.json().get("accessToken")
            (FIX / "codex_auth_session.json").write_text(sess.text)
        except Exception:
            pass
    print(f"  -> accessToken: {'yes' if access_token else 'no'}")
    bearer = {"Authorization": f"Bearer {access_token}"} if access_token else {}
    candidates = [
        ("me",                 "https://chatgpt.com/backend-api/me"),
        ("codex_usage",        "https://chatgpt.com/backend-api/codex/usage"),
        ("codex_analytics",    "https://chatgpt.com/backend-api/codex/analytics"),
        ("codex_settings",     "https://chatgpt.com/backend-api/codex/settings"),
        ("codex_quota",        "https://chatgpt.com/backend-api/codex/quota"),
        ("codex_rate_limits",  "https://chatgpt.com/backend-api/codex/rate_limits"),
        ("rate_limits",        "https://chatgpt.com/backend-api/rate_limits"),
        ("usage",              "https://chatgpt.com/backend-api/usage"),
        ("user_usage",         "https://chatgpt.com/backend-api/user/usage"),
        ("codex_messages_used","https://chatgpt.com/backend-api/codex/messages_used"),
    ]
    found = []
    for label, url in candidates:
        r = probe(label, url, jar, extra_headers=bearer)
        if r and r.status_code == 200 and "json" in r.headers.get("content-type", ""):
            (FIX / f"codex_probe_{label.replace('/', '_')}.json").write_text(r.text)
            found.append((label, url, r))
    return found


def main():
    cf = probe_claude()
    co = probe_codex()
    print("\n=== summary ===")
    for src, label in [(cf, "claude"), (co, "codex")]:
        if not src:
            print(f"  {label}: no JSON endpoints discovered")
            continue
        print(f"  {label}:")
        for tag, url, r in src:
            print(f"    {tag}: {url}")


if __name__ == "__main__":
    main()
