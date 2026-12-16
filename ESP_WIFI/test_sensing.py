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

    def test_short_gap_retains_baseline_without_claiming_quiet(self):
        sensor = self.monitor.sensor
        for i in range(100):
            sensor.feed("R,-55,6", i / 10)
        limit = sensor.limit
        self.assertIsNotNone(limit)
        sensor.feed("A," + ",".join(map(str, [1, 1000, 6] + [0] * 52)), 12)
        paused = sensor.snapshot(12.5)
        self.assertFalse(paused["live"])
        self.assertTrue(paused["radio"])
        sensor.feed("R,-55,6", 14)
        self.assertEqual(sensor.snapshot(14)["status"], "Collecting")
        self.assertEqual(sensor.limit, limit)
        for i in range(1, 12):
            sensor.feed("R,-55,6", 14 + i / 10)
        self.assertEqual(sensor.snapshot(15.2)["status"], "Quiet")
        sensor.feed("R,-55,6", 26)
        self.assertIsNone(sensor.limit)

    def test_channel_change_resets_calibration(self):
        sensor = self.monitor.sensor
        for i in range(100):
            sensor.feed("R,-55,6", i / 10)
        sensor.feed("R,-55,11", 10)
        self.assertIsNone(sensor.limit)
        self.assertEqual(sensor.channel, 11)

    def test_rate_smooths_brief_gaps(self):
        sensor = self.monitor.sensor
        for i in range(16):
            sensor.feed("R,-55,6", i / 10)
        self.assertGreater(sensor.snapshot(2.6)["rate"], 3)

    def test_ripple_phone_association_is_independent_of_motion_samples(self):
        self.monitor.read_line("A," + ",".join(map(str, [1, 1000, 6, 1] + [0] * 51)))
        data = self.monitor.snapshot()
        self.assertTrue(data["ripple"])
        self.assertTrue(data["phone_connected"])
        self.assertFalse(self.monitor.sensor.rows)
        self.monitor.read_line("A," + ",".join(map(str, [2, 1000, 6, 0] + [0] * 51)))
        self.assertIs(self.monitor.snapshot()["phone_connected"], False)
        self.monitor.connection(False, "disconnected")
        self.assertIsNone(self.monitor.snapshot()["phone_connected"])

    def test_forwarded_phone_results_are_kept_in_memory(self):
        self.monitor.read_line("PHONE walk detected")
        self.monitor.read_line("PHONE check 9,42,18")
        self.monitor.read_line("PHONE check 15,42,18")
        self.assertEqual(self.monitor.phone_results["walk"]["outcome"], "detected")
        self.assertEqual(self.monitor.phone_results["check"]["replies"], 9)
        self.assertEqual(self.monitor.phone_results["check"]["median"], 42)
        self.monitor.connection(False, "disconnected")
        self.assertFalse(self.monitor.phone_results)
