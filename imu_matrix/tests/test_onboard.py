from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from limits import Limits, load_limits
from onboard import apply_limits, monitor, parse_reading, readings, supports_attitude
from read_angles import main as read_angles_main, read_angles, read_with_grip


class OnboardTests(unittest.TestCase):
    def test_config(self):
        self.assertTrue(load_limits().command().startswith(b"!L "))
        with TemporaryDirectory() as folder:
            path = Path(folder) / "sample.json"
            data = dict(roll_total_deg=450, pitch_deg=360, yaw_deg=540)
            path.write_text(json.dumps(data))
            self.assertEqual(load_limits(path).command(), b"!L 450 360 540\n")
            for change in [dict(roll_total_deg=0), dict(pitch_deg=65536), dict(yaw_deg=0),
                           dict(roll_total_deg=True), dict(rotate=1)]:
                with self.subTest(change=change), self.assertRaises(ValueError):
                    path.write_text(json.dumps(data | change))
                    load_limits(path)

    def test_protocol_detection_is_passive(self):
        status = b"STATUS uptime_ms=10000 imu_errors=0 matrix_frames=3"
        for suffix, expected in [(b"\n", False), (b" attitude_v=1\r\n", True)]:
            port = Mock()
            port.read_until.return_value = status + suffix
            self.assertEqual(supports_attitude(port), expected)
            port.write.assert_not_called()

    def test_config_requires_correct_readback(self):
        port = Mock()
        port.read_until.side_effect = [b"LIMITS OK 450 70 100\n", b"LIMITS OK 450 75 100\n"]
        limits = Limits(450, 70, 100)
        apply_limits(port, limits)
        port.write.assert_called_once_with(limits.command())
        with self.assertRaises(RuntimeError):
            apply_limits(port, limits)

    def test_board_angles_are_already_adjusted(self):
        self.assertIsNone(parse_reading(b"ATTITUDE state=calibrating"))
        with self.assertRaises(RuntimeError):
            parse_reading(b"ATTITUDE state=stale")
        reading = parse_reading(
            b"ATTITUDE state=ready at_ms=5000 calibrated_ms=2000 roll=-40 pitch=-76 yaw=81 "
            b"roll_total=320 edges=1,-1,1 limits=315,75,80 mode=guidance")
        self.assertEqual((reading.roll, reading.total), (-40, 320))
        self.assertEqual(reading.edges, (1, -1, 1))

    def test_monitor_shows_one_continuous_roll_and_marks_vertical(self):
        packet = (b"ATTITUDE state=ready at_ms=5000 calibrated_ms=2000 roll=-40 pitch=-76 yaw=81 "
                  b"roll_total=320 edges=1,-1,1 limits=315,75,80 mode=guidance roll_state=tracking")
        reading = parse_reading(packet.replace(b"pitch=-76 yaw=81", b"pitch=-376 yaw=481"))
        held = reading._replace(time_ms=5010, pitch=88, roll_state="held")
        pending = held._replace(time_ms=5020, roll_state="pending")
        output, status = StringIO(), StringIO()
        with patch("onboard.readings", return_value=[reading, held, pending]), \
                redirect_stdout(output), redirect_stderr(status):
            monitor(Mock(), None, None, False)
        normal, vertical, unknown = output.getvalue().splitlines()
        self.assertIn("+320.00°", normal)
        self.assertIn("-376.00°", normal)
        self.assertIn("+481.00°", normal)
        self.assertNotIn("相对", output.getvalue())
        self.assertNotIn("累加", output.getvalue())
        self.assertIn("R+", normal)
        self.assertNotIn("-40.00°", normal)
        self.assertIn("Roll/Yaw 保持", vertical)
        self.assertIn("Roll/Yaw 待定", unknown)
        self.assertNotIn("+320.00°", unknown)
        self.assertIn("Roll 翻面为零", status.getvalue())
        self.assertNotIn("Grip", output.getvalue())

    def test_monitor_shows_grip_changes_even_between_imu_samples(self):
        packet = (b"ATTITUDE state=ready at_ms=5000 calibrated_ms=2000 roll=0 pitch=0 yaw=0 "
                  b"roll_total=0 edges=0,0,0 limits=315,75,80 mode=guidance roll_state=tracking grip=")
        for value in (b"", b"30", b"nan"):
            with self.subTest(value=value), self.assertRaises(ValueError):
                parse_reading(packet + value)
        samples = [parse_reading(packet + value) for value in (b"0", b"60", b"0")]
        output = StringIO()
        with patch("onboard.readings", return_value=samples), \
                redirect_stdout(output), redirect_stderr(StringIO()):
            monitor(Mock(), None, None, False)
        before, pressed, released = output.getvalue().splitlines()
        self.assertIn("Grip  0°", before)
        self.assertIn("Grip 60°", pressed)
        self.assertEqual(released, before)

    @patch("read_angles.diagnostics_port")
    def test_usb_stream_needs_no_commands(self, open_port):
        port = open_port.return_value.__enter__.return_value
        port.read_until.side_effect = [
            b"STATUS uptime_ms=42\n", b"RPY,0,1,2", b"RPY,nan,0,1,40\n",
            b"RPY,320.5,181,-380,4294967295\n", b"RPY,320.5,181,-380,4294967295\n",
            b"RPY,1,2,3,bad\n", b"GRIP,60,7\n", b"RPY,321,182.5,-381,8\r\n",
        ]
        stream = read_angles("test")
        self.assertEqual(next(stream), (320.5, 181, -380))
        self.assertEqual(next(stream), (321, 182.5, -381))
        stream.close()
        port.write.assert_not_called()
        open_port.return_value.__exit__.assert_called_once()

    @patch("read_angles.diagnostics_port")
    def test_grip_and_angles_share_one_passive_stream(self, open_port):
        port = open_port.return_value.__enter__.return_value
        port.read_until.side_effect = [
            b"RPY,0,0,0,4294967200\n", b"GRIP,60,4294967295\r\n", b"RPY,1,2,3,5\n",
            b"GRIP,0,6", b"GRIP,30,8\n", b"GRIP,0,bad\n", b"GRIP,0,4294967296\n",
            b"RPY,2,3,4,15\n", b"GRIP,0,20\n", b"RPY,3,4,5,25\n",
        ]
        stream = read_with_grip("test")
        self.assertEqual(next(stream), (1, 2, 3, 60))
        self.assertEqual(next(stream), (2, 3, 4, 60))
        self.assertEqual(next(stream), (3, 4, 5, 0))
        stream.close()
        open_port.assert_called_once_with("test")
        port.write.assert_not_called()
        open_port.return_value.__exit__.assert_called_once()

    @patch("read_angles.diagnostics_port")
    def test_four_columns_require_fresh_grip(self, open_port):
        port = open_port.return_value.__enter__.return_value
        port.read_until.side_effect = [b"RPY,1,2,3,0\n", b"RPY,4,5,6,251\n"]
        with self.assertRaisesRegex(TimeoutError, "Grip"):
            next(read_with_grip())
        port.read_until.side_effect = [b"GRIP,60,10\n", b"RPY,1,2,3,260\n", b"RPY,4,5,6,261\n"]
        stream = read_with_grip()
        self.assertEqual(next(stream), (1, 2, 3, 60))
        with self.assertRaisesRegex(TimeoutError, "Grip"):
            next(stream)

    @patch("read_angles.diagnostics_port")
    def test_grip_column_is_opt_in(self, open_port):
        port = open_port.return_value.__enter__.return_value
        for flags, suffix in [([], ""), (["--grip"], ",60")]:
            port.read_until.side_effect = [b"GRIP,60,10\n", b"RPY,1,2,3,15\n"]
            output = StringIO()
            with patch.object(sys, "argv", ["read_angles.py", "--once", *flags]), \
                    redirect_stdout(output):
                read_angles_main()
            self.assertEqual(output.getvalue(), f"1.000,2.000,3.000{suffix}\n")

    @patch("read_angles.diagnostics_port")
    def test_usb_stream_stops_on_stale_samples(self, open_port):
        port = open_port.return_value.__enter__.return_value
        port.read_until.return_value = b"RPY,1,2,3,5\n"
        stream = read_angles("test")
        with patch("read_angles.time.monotonic", side_effect=[0, 0, 0, 0.1, 1.1]):
            self.assertEqual(next(stream), (1, 2, 3))
            with self.assertRaises(TimeoutError):
                next(stream)

    def test_no_backlog_from_periodic_reports_and_split_lines(self):
        packet = (b"ATTITUDE state=ready at_ms=5000 calibrated_ms=2000 roll=0 pitch=0 yaw=0 "
                  b"roll_total=0 edges=0,0,0 limits=315,75,80 mode=guidance\n")
        port = Mock(in_waiting=512)
        port.read.side_effect = [packet[:12], packet[12:] + b"STATUS test\n" +
                                 packet.replace(b"5000", b"5020") + packet[:5],
                                 packet[5:].replace(b"5000", b"5040")]
        samples = readings(port)
        self.assertEqual(next(samples).time_ms, 5020)
        self.assertEqual(next(samples).time_ms, 5040)
