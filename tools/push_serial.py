#!/usr/bin/env python3
"""
Push refreshed credentials over USB serial.

This is useful when the ESP32 is on a VLAN that the VM cannot reach over LAN.
Opening the serial port may reset the board; firmware waits briefly during boot
for this protocol before starting WiFi sync.
"""
from __future__ import annotations

import argparse
import ast
import glob
import re
import subprocess
import sys
import time
from pathlib import Path

import serial

ROOT = Path(__file__).resolve().parents[1]
SECRETS = ROOT / "firmware" / "secrets.h"
BUILD_SECRETS = ROOT / "tools" / "build_secrets.py"
VENV_PYTHON = ROOT / "tools" / ".venv" / "bin" / "python"


def read_define(name: str) -> str:
    text = SECRETS.read_text()
    m = re.search(rf"^#define\s+{re.escape(name)}\s+(.+)$", text, re.MULTILINE)
    if not m:
        return ""
    value = m.group(1).strip()
    if not value.startswith('"'):
        return value
    try:
        return ast.literal_eval(value)
    except (SyntaxError, ValueError):
        return ""


def auto_port() -> str:
    ports = sorted(glob.glob("/dev/ttyUSB*") + glob.glob("/dev/ttyACM*"))
    if not ports:
        raise SystemExit("No /dev/ttyUSB* or /dev/ttyACM* serial device found")
    return ports[0]


def send_line(ser: serial.Serial, line: str) -> None:
    ser.write(line.encode("utf-8") + b"\n")
    ser.flush()


def wait_for(ser: serial.Serial, prefixes: tuple[str, ...], timeout: float = 8.0) -> str:
    deadline = time.time() + timeout
    while time.time() < deadline:
        raw = ser.readline()
        if not raw:
            continue
        text = raw.decode("utf-8", errors="replace").strip()
        if text:
            print(text)
        if text.startswith(prefixes):
            return text
        if text.startswith("@usage:error"):
            raise SystemExit(text)
    raise SystemExit(f"Timed out waiting for {prefixes}")


def send_value(ser: serial.Serial, key: str, value: str, chunk: int) -> None:
    print(f"  {key}: {len(value)} bytes")
    send_line(ser, f"@usage:start {key}")
    wait_for(ser, ("@usage:started",))
    for i in range(0, len(value), chunk):
        send_line(ser, "@usage:part=" + value[i:i + chunk])
        wait_for(ser, ("@usage:part",), timeout=4.0)
    send_line(ser, f"@usage:commit {key}")
    wait_for(ser, (f"@usage:stored {key}",), timeout=12.0)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default=None, help="serial port; default auto-detect")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--no-build", action="store_true",
                    help="do not regenerate firmware/secrets.h first")
    ap.add_argument("--bearer-only", action="store_true",
                    help="only push CODEX_BEARER")
    ap.add_argument("--boot-wait", type=float, default=1.0,
                    help="seconds to wait after opening serial")
    ap.add_argument("--chunk", type=int, default=160,
                    help="payload bytes per serial part")
    args = ap.parse_args()

    if not args.no_build:
        py = str(VENV_PYTHON if VENV_PYTHON.exists() else Path(sys.executable))
        subprocess.run([py, str(BUILD_SECRETS)], cwd=ROOT, check=True)

    fields = {"codex_bearer": read_define("CODEX_BEARER")}
    if not args.bearer_only:
        fields.update({
            "codex_cookie": read_define("CODEX_COOKIE"),
            "claude_cookie": read_define("CLAUDE_COOKIE"),
            "claude_org": read_define("CLAUDE_ORG_UUID"),
        })

    missing = [k for k, v in fields.items() if not v]
    if missing:
        raise SystemExit(f"Missing values in secrets.h: {', '.join(missing)}")

    port = args.port or auto_port()
    print(f"Opening {port} at {args.baud}")
    with serial.Serial(port, args.baud, timeout=0.2, write_timeout=10) as ser:
        # Avoid holding the ESP32 in reset on adapters wired to DTR/RTS.
        ser.dtr = False
        ser.rts = False
        time.sleep(args.boot_wait)
        ser.reset_input_buffer()

        print("Sending serial refresh")
        send_line(ser, "@usage:begin")
        wait_for(ser, ("@usage:ready",))
        if not args.bearer_only:
            send_line(ser, "@usage:clear_codex")
            wait_for(ser, ("@usage:cleared codex",))
        for key, value in fields.items():
            send_value(ser, key, value, args.chunk)
        send_line(ser, "@usage:end")

        wait_for(ser, ("@usage:ok",), timeout=12.0)
        return 0


if __name__ == "__main__":
    raise SystemExit(main())
