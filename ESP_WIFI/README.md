# ESP_WIFI · Open Wi-Fi Awareness

An ESP32 exhibit about what an open Wi-Fi access point and a web page can learn
about your device the moment you connect. The ESP32 hosts a fake "Free Public
WiFi" network with a captive portal that reads browser-visible info and shows
it back with a warning. A small Python dashboard on the booth laptop shows live
signal + a motion verdict + every visit's full fingerprint.

| Interface | Where |
| --- | --- |
| Visitor portal | join `Free_Public_WiFi`, open <http://192.168.4.1/> |
| Booth dashboard | on the laptop with the ESP32 plugged in, open <http://127.0.0.1:8090/> |

## Quickstart

```sh
git clone https://github.com/basanta-bhandari/SCI_EXBH.git
cd SCI_EXBH/ESP_WIFI

scripts/flash-setup.sh      # one-time setup   (Linux)
scripts/run-dashboard.sh    # start the dashboard
```

Windows: use `scripts\run-dashboard.ps1` (or run `py dashboard.py --open-browser`
by hand — see [BOOTH-SETUP.md](BOOTH-SETUP.md)).

## What each file does

| File | What it does |
| --- | --- |
| `scripts/flash-setup.sh` | one-time host setup: PlatformIO udev rules, Python venv, `pyserial`, optional flash of the prebuilt firmware, optional dashboard-on-login. Each step is prompted and idempotent. |
| `scripts/run-dashboard.sh` | start the booth dashboard, open browser on first ESP32 message (Linux). |
| `scripts/run-dashboard.ps1` | same, Windows PowerShell. |
| `dashboard.py` | reads serial telemetry from the ESP32, serves the dashboard at `127.0.0.1:8090`. Flags: `--open-browser`, `--install-autostart`, `--remove-autostart`. |
| `dashboard.html` | the dashboard UI. Loaded by `dashboard.py` at startup. |
| `src/main.cpp` | ESP32 firmware: open SoftAP + captive portal + USB telemetry. |
| `platformio.ini` | PlatformIO build config (pinned to `espressif32@6.9.0`). |
| `firmware/sci_exbh.bin` | prebuilt app image (flash to offset `0x10000`). No PlatformIO needed to flash — esptool is enough. |
| `firmware/rescue-full.bin` | *Local only, not in the repo* (a full-flash dump contains Bluetooth pairing keys). 4 MB backup of the board's original firmware. Restore with `esptool --port /dev/ttyUSB0 write-flash 0 firmware/rescue-full.bin`. |
| `requirements.txt` | `pyserial==3.5`. |
| `BOOTH-SETUP.md` | step-by-step for the exhibition laptop (Arch + Win 11), including autostart and troubleshooting. |

## Rebuilding the firmware

```sh
pio run                       # compile only
pio run -t upload             # compile + flash to a connected board
```

Stop the dashboard first (it holds the serial port). Use a known-good USB
*data* cable — the marginal ones cause mid-flash aborts.

## What the exhibit shows

- The portal page reads browser-exposed info (OS, browser, GPU, screen, RAM
  hint, fonts, canvas + audio fingerprints, WebRTC local IP, API capabilities,
  network type…) with zero permission and shows it back with a warning.
- Each connected device appears on the dashboard with a live RSSI chart and a
  **MOVING / slight motion / still** verdict derived from signal jitter.
- No passwords, no file uploads, no credential prompts. Only the visitor's own
  data, shown back to them.
- Rule of the booth: visitors must know they're joining a demo network.

## Known limitations

- **HTTP only.** Manual visits must use `http://`, not `https://`.
- **Captive popups are unreliable on modern Android / Samsung.** The dashboard
  and portal both say loudly: if the sign-in window doesn't appear, open
  `http://192.168.4.1/` in a real browser.
- **Max ~8 simultaneous clients** on the SoftAP.
- **Classic ESP32 has no native USB**, so no USB-HID / rubber-ducky mode from
  this board.
