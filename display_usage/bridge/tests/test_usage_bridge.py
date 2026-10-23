import tempfile
import unittest
from io import StringIO
from pathlib import Path
from unittest.mock import patch

import sys

sys.path.insert(0, str(Path(__file__).parents[1]))
import usage_bridge


class UsageBridgeTests(unittest.TestCase):
    def test_make_window_clamps_and_calculates_remaining(self):
        window = usage_bridge.make_window("codex:primary", "CODEX PRIMARY", {
            "usedPercent": 27.25,
            "resetsAt": 123,
            "windowDurationMins": 300,
        })
        self.assertEqual(window.remaining_percent, 72.8)
        self.assertEqual(window.resets_at, 123)

    def test_cursor_web_total_usage(self):
        used, label = usage_bridge._extract_cursor_web_percent(
            "Included Usage\nFirst-party models 19% used\nTotal 42.5% used",
            {},
        )
        self.assertEqual(used, 42.5)
        self.assertEqual(label, "TEAM WEB")

    def test_cursor_web_uses_most_constrained_pool(self):
        used, label = usage_bridge._extract_cursor_web_percent(
            "First-party models 18% used\nThird-party API models 61% used",
            {},
        )
        self.assertEqual(used, 61)
        self.assertEqual(label, "THIRD PARTY")

    def test_cursor_web_current_team_labels_and_reset(self):
        text = "Resets in 26 days\nCursor Models\n17% used\nOther Models\n0% used"
        pools = usage_bridge._extract_cursor_web_pools(text, {})
        reset = usage_bridge._extract_cursor_reset(text)
        self.assertEqual(pools, [(17.0, "CURSOR MODELS"), (0.0, "OTHER MODELS")])
        self.assertGreater(reset, int(usage_bridge.time.time()) + 25 * 86400)

    def test_codex_keeps_two_pools_and_names_them(self):
        windows, _ = usage_bridge._codex_windows({
            "codex_bengalfox": {"primary": {"usedPercent": 0, "windowDurationMins": 10080}},
            "codex": {"primary": {"usedPercent": 22, "windowDurationMins": 10080}},
        }, "codex", {"codex": "CODEX", "codex_bengalfox": "CODEX SPARK"})
        self.assertEqual([window.id for window in windows], ["codex:primary", "codex_bengalfox:primary"])
        self.assertEqual([window.label for window in windows], ["CODEX", "CODEX SPARK"])

    def test_weather_current_conditions(self):
        response = StringIO('{"current":{"time":"2026-08-05T12:00","temperature_2m":31.2,'
                            '"relative_humidity_2m":72,"apparent_temperature":36.1,'
                            '"weather_code":61,"wind_speed_10m":8.4}}')
        with patch.object(usage_bridge.urllib.request, "urlopen", return_value=response):
            weather = usage_bridge.weather_usage({"location": "Shanghai"})
        self.assertEqual(weather.status, "ok")
        self.assertEqual(weather.location, "SHANGHAI")
        self.assertEqual(weather.temperature_c, 31.2)
        self.assertEqual(weather.humidity_percent, 72)
        self.assertEqual(weather.weather_code, 61)

    def test_collector_keeps_provider_failures_isolated(self):
        with tempfile.TemporaryDirectory() as directory:
            config_path = Path(directory) / "config.toml"
            collector = usage_bridge.UsageCollector({}, config_path)
            with patch.object(usage_bridge, "codex_usage", side_effect=RuntimeError("offline")), \
                 patch.object(usage_bridge, "cursor_web_usage", side_effect=RuntimeError("logged out")):
                result = collector.collect()
        self.assertEqual(result["schema_version"], 1)
        self.assertEqual(result["providers"][0]["status"], "error")
        self.assertEqual(result["providers"][1]["status"], "error")


if __name__ == "__main__":
    unittest.main()
