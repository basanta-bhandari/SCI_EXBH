#!/usr/bin/env bash
# SCI_EXBH flash-setup for Linux booth hosts (Arch, Ubuntu, Fedora, ...).
# Idempotent: skip anything already done. Interactive: prompts for sudo once.
#
#   1. Install PlatformIO udev rules so /dev/ttyUSB* is user-writable (no chmod dance)
#   2. Create .venv and install requirements.txt (pyserial)
#   3. Flash the prebuilt firmware (firmware/sci_exbh.bin at 0x10000)
#   4. Install dashboard autostart (opens the browser on desktop login)
#
# Any step can be skipped with env vars: SKIP_UDEV=1, SKIP_VENV=1, SKIP_FLASH=1,
# SKIP_AUTOSTART=1. The flash and autostart steps ask before proceeding.

set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
PROJECT="$(pwd)"
echo "SCI_EXBH flash-setup  (cwd: $PROJECT)"

# --- 1. udev rules ---------------------------------------------------------
UDEV_RULES=/etc/udev/rules.d/99-platformio-udev.rules
if [[ -z "${SKIP_UDEV:-}" && ! -f $UDEV_RULES ]]; then
  echo
  echo ">> Installing PlatformIO udev rules (removes the chmod/setfacl dance)."
  echo "   Needs sudo once; safe, widely-used rules from the PlatformIO project."
  read -r -p "   Proceed? [Y/n] " yn
  case "${yn:-Y}" in
    [Yy]*|'')
      sudo curl -fsSL \
        https://raw.githubusercontent.com/platformio/platformio-core/develop/platformio/assets/system/99-platformio-udev.rules \
        -o "$UDEV_RULES"
      sudo udevadm control --reload-rules
      sudo udevadm trigger
      echo "   udev rules installed. Replug the ESP32 for them to take effect."
      ;;
    *) echo "   skipped." ;;
  esac
else
  echo ">> udev rules: already present, skipped."
fi

# --- 2. venv + requirements -----------------------------------------------
if [[ -z "${SKIP_VENV:-}" ]]; then
  if [[ ! -d .venv ]]; then
    echo ">> Creating Python virtualenv at .venv"
    python3 -m venv .venv
  fi
  echo ">> Installing requirements.txt"
  .venv/bin/python -m pip install --upgrade pip >/dev/null
  .venv/bin/python -m pip install -r requirements.txt
else
  echo ">> venv: skipped."
fi

# --- 3. flash firmware -----------------------------------------------------
FW=firmware/sci_exbh.bin
if [[ -z "${SKIP_FLASH:-}" ]]; then
  if [[ ! -f $FW ]]; then
    echo ">> $FW not found; skipping flash. Build with 'pio run' on a dev host to regenerate."
  else
    echo
    echo ">> Flash $FW to the connected ESP32?"
    echo "   This OVERWRITES the app partition. Rescue backup: firmware/rescue-full.bin"
    read -r -p "   Proceed? [y/N] " yn
    case "${yn:-N}" in
      [Yy]*)
        PORT="${PORT:-/dev/ttyUSB0}"
        if [[ ! -e $PORT ]]; then
          echo "   ERROR: $PORT does not exist. Plug in the ESP32 first, then re-run."
          exit 1
        fi
        .venv/bin/python -m esptool --chip esp32 --port "$PORT" --baud 115200 \
          write-flash 0x10000 "$FW"
        ;;
      *) echo "   skipped." ;;
    esac
  fi
fi

# --- 4. autostart ----------------------------------------------------------
if [[ -z "${SKIP_AUTOSTART:-}" ]]; then
  echo
  echo ">> Install dashboard autostart (opens the browser on desktop login)?"
  read -r -p "   Proceed? [y/N] " yn
  case "${yn:-N}" in
    [Yy]*) .venv/bin/python dashboard.py --install-autostart ;;
    *) echo "   skipped." ;;
  esac
fi

echo
echo "flash-setup finished. Start the dashboard with:  scripts/run-dashboard.sh"
