#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PORT="${ESP32_PORT:-/dev/ttyUSB0}"
RUN_TESTS=1
UPLOAD_FS=1
ERASE=0
FS_ONLY=0
BUILD_SECRETS=1

usage() {
  cat <<'EOF'
Usage: ./flash.sh [options]

Build and flash the ESP32 usage monitor.

Options:
  -p, --port PORT   Serial port to use (default: ESP32_PORT or /dev/ttyUSB0)
      --erase       Erase flash before uploading firmware
      --fs-only     Upload SPIFFS only
      --no-fs       Do not upload SPIFFS after firmware
      --no-test     Skip native tests before flashing
      --no-secrets  Do not regenerate firmware/secrets.h before flashing
  -h, --help        Show this help
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    -p|--port)
      PORT="${2:?missing port after $1}"
      shift 2
      ;;
    --erase)
      ERASE=1
      shift
      ;;
    --fs-only)
      FS_ONLY=1
      RUN_TESTS=0
      BUILD_SECRETS=0
      shift
      ;;
    --no-fs)
      UPLOAD_FS=0
      shift
      ;;
    --no-test)
      RUN_TESTS=0
      shift
      ;;
    --no-secrets)
      BUILD_SECRETS=0
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "Unknown option: $1" >&2
      usage >&2
      exit 2
      ;;
  esac
done

PY="$ROOT/tools/.venv/bin/python"
if [[ ! -x "$PY" ]]; then
  PY="python3"
fi

PIO="$ROOT/tools/.venv/bin/pio"
if [[ ! -x "$PIO" ]]; then
  PIO="pio"
fi

if [[ "$BUILD_SECRETS" -eq 1 ]]; then
  "$PY" "$ROOT/tools/build_secrets.py"
fi

cd "$ROOT/firmware"

if [[ "$RUN_TESTS" -eq 1 ]]; then
  "$PIO" test -e native
fi

if [[ "$ERASE" -eq 1 ]]; then
  "$PIO" run -t erase --upload-port "$PORT"
fi

if [[ "$FS_ONLY" -eq 1 ]]; then
  "$PIO" run -t uploadfs --upload-port "$PORT"
  exit 0
fi

"$PIO" run
"$PIO" run -t upload --upload-port "$PORT"

if [[ "$UPLOAD_FS" -eq 1 ]]; then
  "$PIO" run -t uploadfs --upload-port "$PORT"
fi
