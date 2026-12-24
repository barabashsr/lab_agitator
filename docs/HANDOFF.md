# Lab agitator handoff

## Current state

The firmware builds for ESP32-C3 SuperMini. **No device was erased or flashed.** macOS enumerated an Espressif USB JTAG/serial device at /dev/cu.usbmodem1101, VID 303A and PID 1001. Both the cu and tty endpoints returned Operation not permitted in the Work session. USB enumeration alone does not establish chip model, flash size or firmware state.

The user authorized replacing the existing firmware. The project is in /Users/sergeybarabash/robo/lab_agitator on the Mac. The changes are in the working tree. Open that same directory in a local Codex chat to continue. No dependency on this conversation is needed to rebuild.

## What was completed

- Selected the user's layout A, speed first, with a two-second value reset and dedicated Start/Stop. [Operator guide](controls.md), [interactive simulation](agitator.html) and [screens](oled.png).
- Implemented native ESP-IDF firmware for signed speed, live time and speed adjustment, pause, continuous runs, progress, countdown completion and five NVS presets. [Firmware details](firmware.md).
- Confirmed SuperMini, 1/16 and a Pololu-style STEP/DIR carrier with the user. The exact chip, motor step angle, winding current, encoder detents and real panel address still need bench confirmation. Assumptions are 1.8°, active-low enable, four encoder transitions and the 2.42-inch SSD1309 identified in the user's photo.
- Built the default profile with ESP-IDF 5.4. The final app was 224256 bytes (0x36c00). esptool reported a valid checksum and validation hash. The optional DevKit profile was not built.
- Passed host C++ tests under AddressSanitizer and UndefinedBehaviorSanitizer and initial JavaScript simulator checks. The device helper passed shell syntax checking and detected the USB device. Serial access failed before a write. No hardware tests have passed yet.

## Continue here

1. Review [wiring](wiring.md). Keep VMOT disconnected during USB setup. Check that the selected port belongs to this board. Do not start the motor remotely.
2. Run `./tools/device.sh check` and `./tools/device.sh flash` from the repository root with local serial access. Rebuild first if sources changed or build/ is missing. The helper uses the default SuperMini build. The generated images are ignored by Git.
3. Confirm STOPPED at zero RPM, readable OLED, correct encoder direction and click count, two-second reset, and Start/Stop response. Save and reload a preset after a power cycle. Check timed runs, live edits, pause, reset and timeout with the motor supply still off.
4. Identify the driver chip before strapping 1/16. Verify logic levels, motor current limit, winding pairs, enable polarity and mechanical guarding. Then follow the unloaded tests in the wiring guide. Record actual results here.
