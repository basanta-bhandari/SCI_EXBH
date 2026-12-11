#!/usr/bin/env bash
# One-shot launcher for the SCI_EXBH booth dashboard.
# Uses .venv if present; falls back to system python3 otherwise.
# Opens the default browser once the ESP32 sends its first message.

set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."

if [[ -x .venv/bin/python ]]; then
  PY=.venv/bin/python
else
  PY=python3
  echo "note: .venv not found; using system python3. Run scripts/flash-setup.sh for a clean setup."
fi

exec "$PY" dashboard.py --open-browser "$@"
