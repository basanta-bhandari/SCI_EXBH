#!/usr/bin/env python3
"""Serve the local Wi-Fi exhibition monitor from ESP32 USB serial."""

import argparse
from collections import deque
import errno
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import statistics
import subprocess
import sys
import tempfile
import threading
import time
import webbrowser

import ripple
import serial
from serial.tools import list_ports


BAUD = 115200
HISTORY_SECONDS = 72
VARIATION_SECONDS = 8
STALE_SECONDS = 5
MAX_LINE_BYTES = 4096
PORTAL = "http://192.168.4.1/"
PROJECT = Path(__file__).resolve().parent
STARTUP_NAME = "SCI_EXBH Booth Dashboard"
WINDOWS_RUN_KEY = r"Software\Microsoft\Windows\CurrentVersion\Run"
TELEM_FIELDS = ("up", "heap", "n", "channel", "capacity", "reset")
VISIT_FIELDS = (
    "os", "br", "platform", "cores", "ram", "gpu", "vendor", "scr", "depth",
    "touch", "viewport", "lang", "tz", "theme", "reduced", "cookies", "fonts",
    "dev", "canvas", "fp",
)


class Monitor:
    def __init__(self, diagnostics):
        self.lock = threading.Lock()
        self.sensor = ripple.Monitor()
        self.reference = None
        self.using_ripple = False
        self.phone_results = {}
        self.diagnostics = diagnostics
        self.telem = {}
        self.stations = {}
        self.devices = {}
        self.multi = False
        self.visits = deque(maxlen=25)
        self.ticks = deque(maxlen=30)
        self.simulation = False
        self.connected = False
        self.status = "Waiting for the ESP32 USB connection."
        self.last = None
        self.last_save = None
        self.saved = None
        self.save_error = None
        try:
            cached = json.loads(diagnostics.read_text())
            if isinstance(cached, dict):
                self.saved = cached
        except (OSError, ValueError):
            pass

    def connection(self, connected, status, *, clear=False):
        with self.lock:
            self.connected = connected
            self.status = status
            if not connected or clear:
                self.stations.clear()
                self.devices.clear()
                self.multi = False
                self.ticks.clear()
                self.last = None
                self.sensor = ripple.Monitor()
                self.reference = None
                self.using_ripple = False
                self.phone_results.clear()

    def read_line(self, line):
        if line.startswith("PROFILE "):
            parts = line.split(" ", 2)
            if len(parts) != 3 or not re.fullmatch(r"[0-9]{1,10}", parts[1]):
                return False
            try:
                payload = json.loads(parts[2])
            except ValueError:
                return False
            if not isinstance(payload, dict):
                return False
            fields = {k: v for k, v in payload.items() if k in VISIT_FIELDS
                      and type(v) in (str, int, bool) and len(str(v)) <= 300}
            with self.lock:
                device = self.devices.get(int(parts[1]))
                if device is not None:
                    device["profile"] = fields
            return False
        if line.startswith("PHONE "):
            walk = re.fullmatch(r"PHONE walk (quiet-change|detected|no-change)", line)
            check = re.fullmatch(r"PHONE check (10|[0-9]),([0-9]{1,4}),([0-9]{1,4})", line)
            stamp = time.strftime("%H:%M:%S")
            if walk:
                with self.lock:
                    self.phone_results["walk"] = {"outcome": walk[1], "at": stamp}
            elif check:
                replies, median, spread = map(int, check.groups())
                with self.lock:
                    self.phone_results["check"] = {
                        "replies": replies, "median": median, "spread": spread, "at": stamp,
                    }
            return False
        if line == "SEARCH" or line.startswith(("A,", "C,", "R,")):
            with self.lock:
                if self.sensor.slow:
                    self.sensor = ripple.Monitor()
                    self.reference = None
                try:
                    self.sensor.feed(line, time.monotonic())
                except (ValueError, OverflowError):
                    return False
                self.using_ripple = True
                self.status = "Ripple firmware detected. Open the Sensing tab."
            return True
        if line == "ERROR: ESP32 failed to start the access point.":
            message = line.removeprefix("ERROR: ")
            self.connection(True, message, clear=True)
            self.save_diagnostics({"at": time.time(), "board_error": message})
            return True
        if line.startswith("VISIT "):
            ip, _, body = line[6:].partition(" ")
            try:
                payload = json.loads(body)
            except ValueError:
                return False
            if not isinstance(payload, dict):
                return False
            visit = {k: payload[k] for k in VISIT_FIELDS if k in payload
                     and isinstance(payload[k], (str, int, bool))}
            visit.update(ip=ip[:45], ts=time.strftime("%H:%M:%S"))
            with self.lock:
                self.visits.appendleft(visit)
            return False
        multi = line.startswith("LINKS ")
        if not multi and not line.startswith("TELEM "):
            return False
        try:
            payload = json.loads(line[6:])
        except ValueError:
            return False
        if not isinstance(payload, dict) or not isinstance(payload.get("stations"), list):
            return False
        telem = {key: payload[key] for key in TELEM_FIELDS
                 if type(payload.get(key)) is int and payload[key] >= 0}
        for key in ("ssid", "build"):
            if isinstance(payload.get(key), str):
                telem[key] = payload[key][:80]
        now = time.monotonic()
        with self.lock:
            self.using_ripple = multi
            switched = self.multi != multi
            self.multi = multi
            restarted = telem.get("up", 0) < self.telem.get("up", 0)
            resumed = self.last is None or now - self.last >= STALE_SECONDS
            if restarted or resumed or switched:
                self.devices.clear()
                self.stations.clear()
                self.ticks.clear()
            self.telem = telem
            self.last = now
            self.ticks.append(now)
            seen = set()
            active_devices = {}
            for station in payload["stations"]:
                if not isinstance(station, dict):
                    continue
                mac, rssi = station.get("mac"), station.get("rssi")
                if not isinstance(mac, str) or type(rssi) is not int or not -127 <= rssi <= (0 if multi else -1):
                    continue
                if mac in seen:
                    continue
                if multi:
                    session = station.get("id")
                    if type(session) is not int or session in active_devices:
                        continue
                    device = self.devices.get(session)
                    if device is None or device["mac"] != mac:
                        self.stations.pop(mac, None)
                        device = {"mac": mac, "profile": {}}
                    device["walk"] = station.get("walk", "")
                    device["check"] = station.get("check", "")
                    active_devices[session] = device
                seen.add(mac)
                _, history = self.stations.setdefault(mac, (now, deque()))
                if rssi < 0:
                    history.append((now, rssi))
                while history and history[0][0] < now - HISTORY_SECONDS:
                    history.popleft()
            self.devices = active_devices
            for mac in self.stations.keys() - seen:
                del self.stations[mac]
            # Keep a single reference through changes in station order.
            # Mixing two transmitters would produce false movement.
            if not multi and (restarted or resumed or self.reference not in seen):
                self.reference = next(iter(self.stations), None)
                self.sensor = ripple.Monitor(slow=True)
            channel = telem.get("channel")
            if not multi and self.reference and channel:
                strength = self.stations[self.reference][1][-1][1]
                self.sensor.feed(f"R,{strength},{channel}", now)
            save_due = (restarted or resumed or self.last_save is None or
                        now - self.last_save >= 5)
            if save_due:
                self.last_save = now
                saved = {"at": time.time(), **telem}
        if save_due:
            self.save_diagnostics(saved)
        return True

    def save_diagnostics(self, saved):
        # Persist board diagnostics only. Visitor reports and station IDs stay in RAM.
        temporary = None
        try:
            self.diagnostics.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", delete=False,
                                             dir=self.diagnostics.parent) as file:
                temporary = Path(file.name)
                json.dump(saved, file)
                file.write("\n")
            temporary.replace(self.diagnostics)
        except OSError as error:
            if temporary:
                try:
                    temporary.unlink(missing_ok=True)
                except OSError:
                    pass
            with self.lock:
                self.save_error = str(error)
        else:
            with self.lock:
                self.saved = saved
                self.save_error = None

    def snapshot(self):
        with self.lock:
            now = time.monotonic()
            fresh = self.last is not None and now - self.last < STALE_SECONDS
            stations = []
            devices = {d["mac"]: d.copy() for d in self.devices.values()}
            if fresh:
                for mac, (first, history) in self.stations.items():
                    recent = [value for at, value in history if now - at <= VARIATION_SECONDS]
                    variation = round(statistics.pstdev(recent), 1) if len(recent) >= 4 else None
                    stations.append({"mac": mac, "rssi": history[-1][1] if history else None,
                                     **devices.get(mac, {}), "variation": variation,
                                     "online": int(now - first),
                                     "samples": [[round(now - at, 2), value] for at, value in history]})
            hz = 0
            if fresh and len(self.ticks) > 1 and self.ticks[-1] > self.ticks[0]:
                hz = round((len(self.ticks) - 1) / (self.ticks[-1] - self.ticks[0]), 2)
            return {"simulation": self.simulation,
                    "ripple": self.using_ripple, "multi": self.multi,
                    "phone_connected": self.phone_association(now),
                    "telem": self.telem if fresh else {}, "stations": stations,
                    "visits": list(self.visits), "serial_ok": self.connected,
                    "fresh": fresh, "status": self.status, "hz": hz,
                    "saved": self.saved, "save_error": self.save_error,
                    "portal": PORTAL, "history_seconds": HISTORY_SECONDS,
                    "variation_seconds": VARIATION_SECONDS}

    def phone_association(self, now):
        # Caller holds the monitor lock. The radio packet has a fresh peer bit.
        if self.multi:
            return bool(self.devices) if self.last is not None and now - self.last < STALE_SECONDS else None
        if self.using_ripple and self.sensor.radio:
            last_at, report = self.sensor.radio[-1]
            if now - last_at < 3:
                return bool(report[3])
        return None


def replay(monitor):
    """Feed synthetic signal samples only. Never touch a serial port or saved data."""
    start = time.monotonic()
    index = -300
    while True:
        now = time.monotonic()
        while start + index / 10 <= now:
            offset = (0, 6, -4, 3, -6)[index % 5] if index % 160 >= 110 else index % 2
            with monitor.lock:
                at = start + index / 10
                monitor.sensor.feed(f"R,{-54 + offset},6", at)
                if index % 10 == 0:
                    second = index // 10 + 30
                    wifi = [max(0, 12 - abs(i - 7 - second % 4) * 3) for i in range(16)]
                    ble = [int(i == 4 + second % 5) for i in range(16)]
                    fields = [second * 1000, 1000, 6, 1, 1, 4, sum(wifi) - 4, 7, -94]
                    channels = [0, 2, 0, 0, 1, 4, 2, 0, 0, 1, 3, 0, 0, 0]
                    monitor.sensor.feed("A," + ",".join(map(str, fields + channels + wifi + ble)), at)
            index += 1
        time.sleep(0.05)


def read_serial(monitor, port, open_browser):
    while True:
        device = port
        if device == "auto":
            candidates = [item.device for item in list_ports.comports()
                          if (item.vid, item.pid) == (0x1A86, 0x7523)]
            if len(candidates) != 1:
                status = ("Several CH340 adapters found. Start the dashboard with an explicit serial port."
                          if candidates else "Waiting for the ESP32 USB connection.")
                monitor.connection(False, status)
                time.sleep(2)
                continue
            device = candidates[0]
        try:
            connection = serial.Serial(port=None, baudrate=BAUD, timeout=1)
            connection.port = device
            connection.dtr = False
            connection.rts = False
            if os.name == "posix":
                connection.exclusive = True
            with connection:
                monitor.connection(True, f"{device} is open. Waiting for board telemetry.")
                partial = bytearray()
                overflow = False
                while True:
                    chunk = connection.read_until(size=MAX_LINE_BYTES)
                    if not chunk:
                        continue
                    if len(partial) + len(chunk) > MAX_LINE_BYTES:
                        overflow = True
                    if not overflow:
                        partial.extend(chunk)
                    if not chunk.endswith(b"\n"):
                        continue
                    if not overflow and monitor.read_line(partial.decode("utf-8", "replace").strip()):
                        if open_browser:
                            threading.Thread(target=open_browser, daemon=True).start()
                            open_browser = None
                    partial.clear()
                    overflow = False
        except (serial.SerialException, OSError) as error:
            if getattr(error, "errno", None) in (errno.EACCES, errno.EPERM):
                status = f"Serial access denied for {device}. Check the USB serial permissions."
            else:
                status = f"Could not read {device}. Retrying USB connection."
            monitor.connection(False, status)
            time.sleep(2)


def install_autostart(launch_args):
    if sys.platform == "win32":
        import winreg

        executable = Path(sys.executable)
        windowless = executable.with_name("pythonw.exe")
        if windowless.is_file():
            executable = windowless
        command = subprocess.list2cmdline([str(executable), *launch_args])
        if len(command.encode("utf-16-le")) // 2 > 260:
            raise OSError("Move the dashboard folder to a shorter path and retry.")
        with winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER, WINDOWS_RUN_KEY,
                                access=winreg.KEY_SET_VALUE) as key:
            winreg.SetValueEx(key, STARTUP_NAME, 0, winreg.REG_SZ, command)
        return "Windows startup for the current user"

    entry = linux_autostart_path()
    entry.parent.mkdir(parents=True, exist_ok=True)
    command = []
    for arg in (sys.executable, *launch_args):
        escaped = "".join("\\" + char if char in '\\"$`' else char for char in arg)
        command.append('"' + escaped.replace("\\", "\\\\").replace("%", "%%") + '"')
    entry.write_text(f"[Desktop Entry]\nType=Application\nName={STARTUP_NAME}\n"
                     f"Exec={' '.join(command)}\nTerminal=false\n", encoding="utf-8")
    return str(entry)


def remove_autostart():
    if sys.platform == "win32":
        import winreg

        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, WINDOWS_RUN_KEY,
                                access=winreg.KEY_SET_VALUE) as key:
                winreg.DeleteValue(key, STARTUP_NAME)
        except FileNotFoundError:
            pass
    else:
        linux_autostart_path().unlink(missing_ok=True)


def linux_autostart_path():
    if not sys.platform.startswith("linux"):
        raise OSError("Desktop auto-start is supported on Linux and Windows.")
    config_dir = Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config")
    return config_dir / "autostart" / "sci-exbh-dashboard.desktop"


def default_diagnostics_path():
    if sys.platform == "win32":
        state_dir = Path(os.environ.get("LOCALAPPDATA") or Path.home() / "AppData" / "Local")
    else:
        state_dir = Path(os.environ.get("XDG_STATE_HOME") or Path.home() / ".local" / "state")
    return state_dir / "sci-exbh" / "last-board.json"


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_POST(self):
        origins = {f"http://{host}:{self.server.server_port}" for host in ("127.0.0.1", "localhost")}
        if self.path != "/calibrate" or self.headers.get("Origin") not in origins:
            self.send_error(403)
            return
        with self.server.monitor.lock:
            self.server.monitor.sensor.calibrate(30)
        self.send_response(204)
        self.end_headers()

    def do_GET(self):
        if self.path == "/ripple":
            body = self.server.ripple
            content_type = "text/html; charset=utf-8"
        elif self.path == "/api":
            with self.server.monitor.lock:
                monitor = self.server.monitor
                now = time.monotonic()
                data = monitor.sensor.snapshot(now)
                data["usb"] = monitor.connected
                data["simulation"] = monitor.simulation
                data["phone_connected"] = monitor.phone_association(now)
                data["phone_results"] = dict(monitor.phone_results)
                data["multi"] = monitor.multi
            body = json.dumps(data).encode()
            content_type = "application/json"
        elif self.path == "/data":
            body = json.dumps(self.server.monitor.snapshot()).encode()
            content_type = "application/json"
        elif self.path == "/":
            body = self.server.page
            content_type = "text/html; charset=utf-8"
        elif self.path == "/favicon.ico":
            self.send_response(204)
            self.end_headers()
            return
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


class LocalServer(ThreadingHTTPServer):
    # Windows address reuse can allow two servers to bind the same port.
    allow_reuse_address = sys.platform != "win32"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("serial_port", nargs="?", default="auto",
                        help="USB serial device such as /dev/ttyUSB0, COM3, or auto (CH340)")
    parser.add_argument("http_port", nargs="?", type=int, default=8090)
    parser.add_argument("--open-browser", action="store_true",
                        help="open the host's default browser on the first live telemetry packet")
    parser.add_argument("--demo", action="store_true", help="show synthetic signal data without USB")
    startup = parser.add_mutually_exclusive_group()
    startup.add_argument("--install-autostart", action="store_true",
                         help="start the dashboard automatically at Linux or Windows login")
    startup.add_argument("--remove-autostart", action="store_true",
                         help="remove the current user's dashboard startup entry")
    parser.add_argument("--diagnostics", type=Path, help="override the board diagnostics file")
    args = parser.parse_args()
    if args.demo and (args.install_autostart or args.remove_autostart):
        parser.error("Demo mode is for a single run only.")
    if args.remove_autostart:
        try:
            remove_autostart()
        except OSError as error:
            parser.exit(1, f"Could not remove desktop auto-start: {error}\n")
        print("Removed the dashboard startup entry.")
        return
    if args.install_autostart:
        launch_args = [str(PROJECT / "dashboard.py"), args.serial_port, str(args.http_port),
                       "--open-browser"]
        if args.diagnostics is not None:
            launch_args.extend(("--diagnostics", str(args.diagnostics.expanduser().resolve())))
        try:
            entry = install_autostart(launch_args)
        except OSError as error:
            parser.exit(1, f"Could not install desktop auto-start: {error}\n")
        print(f"Installed desktop auto-start at {entry}")
        return
    monitor = Monitor(args.diagnostics or default_diagnostics_path())
    with LocalServer(("127.0.0.1", args.http_port), Handler) as server:
        server.monitor = monitor
        server.ripple = (PROJECT / "ripple.html").read_bytes()
        server.page = (PROJECT / "dashboard.html").read_bytes()
        url = f"http://127.0.0.1:{server.server_port}/"
        print(f"Dashboard at {url} using serial {args.serial_port}", flush=True)

        def open_browser():
            webbrowser.open(url)

        if args.demo:
            monitor.status = "Demo mode. USB is off. Select Sensing to see sample readings."
            monitor.saved = None
            monitor.simulation = True
            server.ripple = server.ripple.replace(b'>Ripple<', b'>Ripple (simulation)<')
            url += "#sensing"
            threading.Thread(target=replay, daemon=True, args=(monitor,)).start()
            if args.open_browser:
                threading.Thread(target=open_browser, daemon=True).start()
        else:
            threading.Thread(target=read_serial, daemon=True, args=(
                monitor, args.serial_port, open_browser if args.open_browser else None)).start()
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
