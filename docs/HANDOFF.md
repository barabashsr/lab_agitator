# Lab agitator handoff

## Current state

**Board identified, flash pending.** Local serial access now works. With USB only, `./tools/device.sh check` at `/dev/cu.usbmodem1101` identified an ESP32-C3 QFN32 revision 0.4, embedded 4 MB XMC flash, 40 MHz crystal and native USB Serial/JTAG. The hardware address reported by esptool matched the USB serial number. The board was then disconnected for OLED and encoder wiring. No erase, write or motor start was requested by the check.

The user authorized replacing the existing firmware and requested incremental commits. The [grouped SuperMini pinout](wiring.md#all-connections) uses OLED SDA/SCL on 0/1, A4988 STEP/DIR on 3/4, encoder CLK/DT/SW on 5/6/7, Start/Stop on 10 and a three-wire DS18B20 on 20 (RX). **Check that SW has moved off GPIO10.** Disconnect EN from GPIO2 and remove its pull-up. Wire A4988 EN to logic GND. The motor can hold current at rest. Keep VMOT disconnected during USB setup. Do not start the motor remotely.

## Implementation and checks

- [Layout A](controls.md) uses signed RPM first, live speed and time edits, two-second reset, dedicated Start/Stop, pause, countdown, continuous mode and five NVS presets. [Simulator](agitator.html) · [Screens](oled.png).
- The optional [DS18B20](wiring.md#ds18b20-temperature-probe) uses a 4.7 kΩ pull-up from DQ to 3V3. It reports °C below RPM and as `temp_c` over USB. No thermal interlock is implemented. An absent probe leaves the rest of the controller usable. Twelve simulator frames matched the firmware framebuffer across valid and missing readings and both RPM edit states. A real probe has yet to be checked.
- The firmware now requires a fresh press after timeout or display recovery. Loss of a frame transfer or 250 ms without a fresh frame stops the run. [Read-only USB diagnostics](firmware.md#usb-status) report panel address, buttons, encoder detents, storage, timer and driver outputs.
- ESP-IDF 5.4 built the SuperMini image from `b0380ed` (254272 bytes) with `IDF_COMPONENT_MANAGER=1` for the pinned Espressif drivers. The image checksum and validation hash passed. Host tests passed for both pin maps. The optional DevKit profile built separately in `build-devkit/` and must stay off the SuperMini.
- Host C++ tests passed under AddressSanitizer and UndefinedBehaviorSanitizer. The USB reader passed unit tests and simulated serial checks, including restart, stalled timer, GPIO fault, OLED loss and counter rollover. The simulator passed the panel sequence, pause and timeout. These checks do not establish that the peripherals work on the bench.

## Continue here

1. After USB reconnection, verify the board identity again and run [the flash procedure](firmware.md#flashing-the-supermini) from the repository root. Rebuild if sources have changed. The helper uses `build/` and does not request a full erase.
2. Run `./tools/device.sh idle`, then `./tools/device.sh monitor`. Follow the [OLED and encoder test](wiring.md#oled-and-encoder-first). Record the detected address, actual screen appearance, temperature response to gentle warming, detents, reset and save/load after a power cycle.
3. With the Start/Stop button fitted and VMOT still off, check timed runs, live edits, pause, stop from a submenu and timeout. Verify no restart after power cycling.
4. The user confirmed the A4988. Set MS1, MS2 and MS3 high for 1/16 microstepping. Confirm step angle, winding pairs, current limit, logic levels, EN grounded and mechanical guarding. The defaults assume 1.8°, four encoder transitions and the pictured 2.42-inch SSD1309. Follow the [unloaded tests](wiring.md#driver-and-motor) with the wire removed.
