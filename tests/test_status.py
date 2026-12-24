import contextlib
from io import BytesIO, StringIO
import unittest

from tools.status import listen


def report(ms, ticks, oled="0x3C", step=0):
    return (f"\033[0;32mI ({ms}) agitator: ms={ms} state=STOPPED rpm=0.0 time=00:00:00 "
            f"field=RPM oled={oled} nvs=ready presets=0 enc=0 push=0 start=0 "
            f"en=1 step={step} dir=1 ticks={ticks} pulses=0\033[0m\r\n").encode()


class StatusTest(unittest.TestCase):
    def check(self, data):
        out = StringIO()
        with contextlib.redirect_stdout(out):
            listen(BytesIO(b"boot log\n" + data), True)
        return out.getvalue()

    def test_idle_and_counter_wrap(self):
        for panel in ("offline", "0x3C", "0x3D"):
            data = b"".join(report(1000 + i*2000, (i*40000 - 30) % (1 << 32), panel)
                            for i in range(3))
            self.assertIn(f"Idle check passed. OLED {panel}", self.check(data))

    def test_faults(self):
        first = report(1000, 20000)
        for fault in (report(3000, 60000, step=1), report(3000, 60000, "offline"),
                      report(20, 400), report(3000, 20000),
                      report(3000, 60000).replace(b"en=1", b"en=0"),
                      report(3000, 60000).replace(b"pulses=0", b"pulses=1")):
            with self.subTest(fault=fault), self.assertRaises(ValueError):
                self.check(first + fault)

    def test_fixed_enable(self):
        data = report(1000, 20000) + report(5000, 100000)
        for value in (b"NA", b"-0.1", b"125.0"):
            result = self.check(data.replace(b"en=1", b"temp_c=" + value + b" en=fixed"))
            self.assertIn("Motor current can still flow", result)
            self.assertIn("temp_c=" + value.decode(), result)

    def test_idle_restored_settings(self):
        data = (report(1000, 20000) + report(5000, 100000)).replace(
            b"rpm=0.0 time=00:00:00", b"restored=1 autosaves=0 rpm=-2.8 time=00:00:15")
        self.assertIn("Idle check passed", self.check(data))
        for fault in (data.replace(b"restored=1", b"restored=0"),
                      data.replace(b"-2.8", b"-150.1"),
                      data.replace(b"-2.8", b"+2.8", 1),
                      data.replace(b"00:00:15", b"00:60:15"),
                      data.replace(b"pulses=0", b"pulses=1")):
            with self.assertRaises(ValueError):
                self.check(fault)
        for rpm in (b"+150.0", b"-150.0", b"+100.0"):
            self.assertIn("Idle check passed", self.check(data.replace(b"-2.8", rpm)))
