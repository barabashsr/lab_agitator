"""Listen to the agitator without sending commands or requesting a reset."""
import errno
import re
import sys
import time

import serial


def check_idle(fields, previous):
    expected = dict(state="STOPPED", nvs="ready",
                    push="0", start="0", step="0", pulses="0")
    if fields.get("restored") == "1":
        if not re.fullmatch(r"0\.0|[+-](?:\d{1,2}\.\d|1[0-4]\d\.\d|150\.0)", fields.get("rpm", "")):
            raise ValueError("Invalid restored RPM")
        if not re.fullmatch(r"\d\d:[0-5]\d:[0-5]\d", fields.get("time", "")):
            raise ValueError("Invalid restored interval")
    else:
        expected.update(rpm="0.0", time="00:00:00")
    for key, value in expected.items():
        if fields.get(key) != value:
            raise ValueError(f"Expected {key}={value}, got {fields.get(key)}")
    if fields.get("en") not in ("fixed", "1"):
        raise ValueError("Expected fixed EN wiring or a high EN output")
    if fields.get("oled") not in ("0x3C", "0x3D", "offline"):
        raise ValueError("Missing or invalid OLED status")
    ms, ticks = int(fields["ms"]), int(fields["ticks"])
    if previous:
        for key in ("oled", "restored", "rpm", "time"):
            if previous.get(key) != fields.get(key):
                raise ValueError(f"{key} changed during the test")
        elapsed = ms - int(previous["ms"])
        count = (ticks - int(previous["ticks"])) % (1 << 32)
        if elapsed <= 0 or abs(count - 20 * elapsed) > max(40, elapsed):
            raise ValueError(f"Unexpected timer rate or restart ({count} ticks in {elapsed} ms)")


def listen(port, idle):
    previous = None
    first_ms = None
    deadline = time.monotonic() + 12
    while not idle or time.monotonic() < deadline:
        raw = port.readline()
        if not raw:
            continue
        line = raw.decode(errors="replace").rstrip()
        print(line, flush=True)
        if not idle or "agitator: ms=" not in line:
            continue
        fields = dict(re.findall(r"(\w+)=([\w:+.*-]+)", line))
        check_idle(fields, previous)
        previous = fields
        ms = int(fields["ms"])
        if first_ms is None:
            first_ms = ms
        if ms - first_ms >= 4000:
            panel = fields["oled"]
            if panel == "offline":
                panel = "offline (controls locked)"
            print(f"Idle check passed. OLED {panel}.")
            if fields["en"] == "fixed":
                print("EN wired low by design. Idle means no steps. Motor current can still flow.")
            return
    raise ValueError("No complete four-second status window within 12 seconds")


if __name__ == "__main__":
    try:
        with serial.Serial(port=None, baudrate=115200, timeout=0.5) as device:
            # Follow ESP-IDF Monitor's no-reset sequence. Clearing DTR before
            # RTS at open resets native USB Serial/JTAG on this Mac.
            device.dtr = device.rts = True
            device.port = sys.argv[2]
            device.open()
            try:
                device.rts = False
                device.dtr = False
            except OSError as error:
                # Pseudo-terminals replaying a capture have no modem lines.
                if error.errno != errno.ENOTTY:
                    raise
            device.reset_input_buffer()
            listen(device, sys.argv[1] == "idle")
    except KeyboardInterrupt:
        pass
    except (OSError, KeyError, ValueError) as error:
        sys.exit(f"USB status check failed: {error}")
