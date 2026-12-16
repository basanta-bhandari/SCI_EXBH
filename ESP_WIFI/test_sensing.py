import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import dashboard


class SensingTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.monitor = dashboard.Monitor(Path(temp.name) / "state.json")

    def booth(self, tick, stations):
        packet = dict(channel=6, up=tick, stations=[
            dict(mac=name, rssi=value) for name, value in stations])
        with patch("dashboard.time.monotonic", return_value=tick * 1.21):
            self.monitor.read_line("TELEM " + json.dumps(packet))

    def test_slow_samples_and_reference_changes(self):
        for i in range(15):
            stations = [("one", -50), ("two", -80)]
            self.booth(i, stations[::-1] if i % 2 else stations)
        sensor = self.monitor.sensor
        self.assertTrue(sensor.limit)
        self.assertEqual(sensor.rows[-1][2], 0)
        self.booth(15, [("one", -68)])
        self.assertTrue(sensor.rows[-1][-1])
        self.booth(16, [("two", -80)])
        self.assertIsNone(self.monitor.sensor.limit)
        self.booth(17, [])
        self.assertFalse(self.monitor.sensor.rows)

    def test_ripple_usb(self):
        self.assertFalse(self.monitor.read_line("R,invalid,6"))
        for _ in range(14):
            self.monitor.read_line("C,-55,6," + ",".join(["10"] * 48))
        sensor = self.monitor.sensor
        self.assertEqual(sensor.mode, "CSI")
        self.assertEqual(sum(sensor.rows[-1][3]), 48)
        self.monitor.read_line("A," + ",".join(map(str, [1, 1000, 6] + [0] * 52)))
        self.assertEqual(len(sensor.radio), 1)
        sensor.calibrate(30)
        self.assertFalse(sensor.rows)
        self.monitor.connection(False, "disconnected")
        self.assertFalse(self.monitor.sensor.radio)

    def test_baseline_and_expiry(self):
        sensor = self.monitor.sensor
        for i in range(100):
            sensor.feed("R,-50,6", i / 10)
        self.assertEqual(sensor.snapshot(10)["status"], "Quiet")
        sensor.feed("R,-70,6", 10)
        self.assertEqual(sensor.snapshot(10)["status"], "Activity")
        self.assertFalse(sensor.snapshot(13)["live"])
