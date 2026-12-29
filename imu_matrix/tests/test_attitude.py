import math
from pathlib import Path
import sys
import unittest
from unittest.mock import Mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from attitude import Sample, angles, display_roll, parse_sample, read_samples


UP = (0, 0, 1)
BIAS = (-3, 1.5, -0.4)


def stationary(accel=UP):
    return [Sample(i * 20, i, accel, BIAS) for i in range(101)]


class AttitudeTests(unittest.TestCase):
    def test_inverted_roll_is_zero_and_wraps_continuously(self):
        for roll, expected in [(180, 0), (-180, 0), (179, 1), (-179, -1),
                               (150, 30), (-150, -30), (0, -180)]:
            with self.subTest(roll=roll):
                self.assertAlmostEqual(display_roll(roll), expected)

    def test_display_roll_keeps_turns_from_a_nonzero_start(self):
        for sign in (-1, 1):
            previous = None
            for angle in [*range(120, 721), *range(720, -1, -1)]:
                raw = (360 - sign * angle) % 360 - 180
                previous = display_roll(raw, previous)
                self.assertAlmostEqual(previous, sign * angle)

    def test_relative_yaw_when_tilted(self):
        # At roll 60 and pitch 30, a turn about world up uses all three gyro axes.
        up = (-0.5, 0.75, math.sqrt(3) / 4)
        samples = stationary(up)
        gyro = tuple(b + 90 * a for b, a in zip(BIAS, up))
        samples.extend(Sample(i * 20, i, up, gyro) for i in range(101, 151))
        readings = list(angles(samples))
        self.assertAlmostEqual(readings[0][2], 0)
        for actual, expected in zip(readings[-1], (60, 30, 90)):
            self.assertAlmostEqual(actual, expected)

    def test_roll_during_motion(self):
        samples = stationary()
        for i in range(1, 51):
            roll = math.radians(-90 * i / 50)
            accel = (0, math.sin(roll), math.cos(roll))
            gyro = (BIAS[0] - 90, BIAS[1], BIAS[2])
            samples.append(Sample(2000 + i * 20, 100 + i, accel, gyro))
        self.assertAlmostEqual(list(angles(samples))[-1][0], -90)

    def test_reject_acceleration_and_correct_tilt(self):
        samples = stationary()
        samples.append(Sample(2020, 101, (2, 0, 1), BIAS))
        samples.extend(Sample(i * 20, i, (0.5, 0, math.sqrt(3) / 2), BIAS)
                       for i in range(102, 302))
        readings = list(angles(samples))
        self.assertAlmostEqual(readings[1][1], 0)
        self.assertAlmostEqual(readings[-1][1], -30, delta=0.02)

    def test_moving_start_then_stationary(self):
        samples = stationary()
        samples[50] = Sample(1000, 50, UP, (0, 0, 90))
        self.assertEqual(list(angles(samples)), [])
        samples.extend(Sample(i * 20, i, UP, BIAS) for i in range(101, 161))
        for angle in list(angles(samples))[-1]:
            self.assertAlmostEqual(angle, 0)

    def test_turn_near_end_of_calibration_is_not_bias(self):
        samples = stationary()
        for i in range(71, 101):
            samples[i] = Sample(i * 20, i, UP, (BIAS[0], BIAS[1], BIAS[2] + 15))
        self.assertEqual(list(angles(samples)), [])

    def test_board_time_wrap_and_lost_reference(self):
        samples = [s._replace(time_ms=(s.time_ms - 1000) % 2**32) for s in stationary()]
        self.assertEqual(list(angles(samples)), [(0, 0, 0)])
        for ms in (0, 1500):
            with self.subTest(ms=ms), self.assertRaises(RuntimeError):
                list(angles(samples + [Sample(ms, 102, UP, BIAS)]))


class DiagnosticsTests(unittest.TestCase):
    status = b"STATUS uptime_ms=789 samples=42"
    sample = (b"IMU_SAMPLE address=0x6B who=0x05 counter=16777215 "
              b"accel_g=0,0,1 gyro_dps=-3,1.5,-0.4 temp_c=35.5 age_ms=4")

    def test_split_frames_duplicate_and_counter_wrap(self):
        frame = self.status + b"\r\n" + self.sample + b"\r\n"
        wrapped = frame.replace(b"16777215", b"0").replace(b"789", b"809")
        port = Mock(in_waiting=64)
        port.read.side_effect = [b"startup\n" + frame[:8], frame[8:], frame + wrapped]
        samples = read_samples(port)
        self.assertEqual(next(samples), Sample(785, 16777215, UP, BIAS))
        port.write.assert_not_called()
        self.assertEqual(next(samples), Sample(805, 0, UP, BIAS))
        port.write.assert_called_once_with(b"i")

    def test_ignore_invalid_samples(self):
        for old, new in [(b"age_ms=4", b"age_ms=101"), (b"0x05", b"0x01"),
                         (b"0,0,1", b"0,0"), (b"-3", b"nan"), (b"1.5", b"inf")]:
            with self.subTest(field=new):
                self.assertIsNone(parse_sample(self.status, self.sample.replace(old, new)))


if __name__ == "__main__":
    unittest.main()
