#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PORT="${ESP32_PORT:-/dev/ttyUSB0}"
ARGS=()

usage() {
  cat <<'EOF'
Usage: ./refresh_creds.sh [options]

Refresh Claude/Codex credentials over USB serial.

Options:
  -p, --port PORT   Serial port to use (default: ESP32_PORT or /dev/ttyUSB0)
      --bearer-only Push only the short-lived Codex bearer token
      --no-build    Do not regenerate firmware/secrets.h before pushing
  -h, --help        Show this help

Any other option is passed through to tools/push_serial.py.
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    -p|--port)
      PORT="${2:?missing port after $1}"
      shift 2
      ;;
    --bearer-only|--no-build)
      ARGS+=("$1")
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      ARGS+=("$1")
      shift
      ;;
  esac
done

PY="$ROOT/tools/.venv/bin/python"
if [[ ! -x "$PY" ]]; then
  PY="python3"
fi

exec "$PY" "$ROOT/tools/push_serial.py" --port "$PORT" "${ARGS[@]}"
