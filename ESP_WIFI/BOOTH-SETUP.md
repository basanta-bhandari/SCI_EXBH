# SCI_EXBH exhibition computer

Clone the repository on the exhibition computer and follow the
[README setup](README.md#run-the-dashboard-on-a-fresh-clone) to install pySerial.
If you have a copy of the offline `SCI_EXBH-booth.zip` bundle, you can extract it
instead. The offline bundle includes pySerial. Keep the dashboard folder in a
permanent location so the login launcher can find it. The exhibition computer
needs Python 3.9 or later and a desktop browser. Bring the ESP32 with the
exhibition firmware already installed.

For a clone with the virtual environment from the README, substitute
`.venv/bin/python` for `python3` on Arch or `.\.venv\Scripts\python.exe` for
`py` on Windows in the commands below.

## Arch Linux

- Plug the ESP32 into the exhibition computer with a USB data cable. Check
   `ls -l /dev/ttyUSB*`. If the port is owned by `uucp` and the exhibition
   account lacks serial access, run `sudo usermod -aG uucp "$USER"` once, then
   sign out and back in.
- From the dashboard directory, run `python3 dashboard.py --install-autostart`
   under the exhibition account.
- Sign out and back in to test login startup. The dashboard waits for the board
   and opens the default browser when the first board message arrives.

For an immediate test from a terminal, run `python3 dashboard.py --open-browser`.
Stop that terminal instance with Ctrl+C before testing login startup.

## Windows 11 fallback

- Plug in the ESP32 and check **Device Manager → Ports (COM & LPT)** for the
   CH340. Confirm Python is available with `py --version`. Use `python` in the
   following commands if that's how Python is installed on the booth computer.
- In the dashboard directory, run `py dashboard.py --install-autostart` under
   the exhibition account. This adds a startup entry for that account.
- Sign out and back in to test login startup. The first board message opens
   the dashboard in the default browser.

For an immediate test, use `py dashboard.py --open-browser`. If more than one
CH340 appears, specify the board's port, for example
`py dashboard.py COM5 --install-autostart`. On Linux, use the corresponding
`/dev/ttyUSB*` path.

## Check the exhibit

- On the host, the dashboard is at **http://127.0.0.1:8090/**. Unplug and
  reconnect the board while the page is open. The same page should go offline
  and return to live readings.
- On a visitor device, join **Kanti_Wifi_Exhibiton** on the updated Kanti board, or **Free_Public_WiFi** on the older awareness firmware. If the sign-in popup fails,
  stay connected and type **http://192.168.4.1/** in the browser. The booth
  network provides the demo page locally.
- The board diagnostic checkpoint is under
  `${XDG_STATE_HOME:-~/.local/state}/sci-exbh/` on Arch or
  `%LOCALAPPDATA%\sci-exbh\` on Windows. The file is `last-board.json`.
- To remove login startup, run `python3 dashboard.py --remove-autostart` on
  Arch or `py dashboard.py --remove-autostart` on Windows.
