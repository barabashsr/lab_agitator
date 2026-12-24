# Lab agitator handoff

## Current state

**Firmware `c6ba4a5` flashed and booted on USB with motor power off.** The SuperMini on `/dev/cu.usbmodem1101` identified as an ESP32-C3 QFN32 revision 0.4 with 4 MB XMC flash and a 40 MHz crystal. The USB serial number matched the hardware address. The first flash required [manual USB download mode](firmware.md#recovery-if-the-native-usb-port-opens-but-stays-silent). All three region digests matched, and a watchdog reset booted the app from flash.

## USB bench results

- Firmware `b0380ed` started STOPPED at zero RPM and zero time. OLED transfers passed at 0x3C. NVS opened with zero presets. The DS18B20 is absent as expected (`temp_c=NA`). The idle test saw 80000 timer callbacks over four seconds, low STEP and zero pulses.
- The encoder button selected RPM editing. Clockwise turned positive. With the original four-transition decoder, six physical clicks changed +0.3 to +0.6 RPM. The SuperMini setting was changed to two transitions per click. The calibrated build was flashed to the application partition. The bootloader, application and partition table all matched on readback. The idle test passed again.
- On the calibrated build, slow clockwise and counterclockwise turns registered 0.1 RPM steps in both directions. A press at 85893 ms cleared −0.5 RPM and exited the editor at 87893 ms, exactly two seconds later. The rapid-turn speed increment also engaged.
- On `9a252a9` with motor power off, Start/Stop on GPIO10 was detected. Repeated starts at 0 RPM showed SET RPM and produced no pulses. At +0.5 RPM and 00:10:30, PLAY counted down. The pulse counter advanced by 240 commands over nine steady seconds (26.67 Hz). A manual stop at 26.624 seconds restored 00:10:30, STEP low, 709 total commands. These are firmware counts. Electrical timing and shaft motion remain unmeasured.
- Opening the old USB monitor reset the board. The corrected monitor preserved +0.6 RPM, edit mode and running uptime across two reconnects. Keep VMOT off during setup.
- On `c6ba4a5` the application was updated at 0x10000. All three digests matched before the watchdog reset. macOS reported a disconnected port during reset. The board reappeared and passed the idle check with 80000 ticks over four seconds, OLED 0x3C, zero pulses and no probe. The user reported the OLED froze progress on pause, stayed in PLAY at zero speed and reset on hold. The USB capture showed only idle before disconnection. Repeat the [run button test](wiring.md#run-button-test) to capture the pulse counts.

## Wiring

The [grouped SuperMini pinout](wiring.md#all-connections) uses OLED SDA/SCL on 0/1, A4988 STEP/DIR on 3/4, encoder CLK/DT/SW on 5/6/7, Start/Stop on 10 and an optional three-wire DS18B20 on 20 (RX). **Check that SW has moved off GPIO10.** Disconnect EN from GPIO2 and remove its pull-up. Wire A4988 EN to logic GND. The motor can hold current at rest. Keep VMOT disconnected during USB setup. Do not start the motor remotely.

## Implementation and checks

- [Layout A](controls.md) uses signed RPM first, live speed and time edits, two-second encoder reset, countdown, continuous mode and five NVS presets. [Simulator](agitator.html) · [Screens](oled.png).
- Tap the separate button to start, pause or resume. Hold for two seconds to stop and restore the configured time. During PLAY, zero RPM cuts STEP pulses while time continues. Moving away from zero automatically restores the pulse train. An explicit pause survives speed edits.
- The optional [DS18B20](wiring.md#ds18b20-temperature-probe) uses a 4.7 kΩ pull-up from DQ to 3V3. It reports °C below RPM and as `temp_c` over USB. No thermal interlock is implemented. An absent probe leaves the rest of the controller usable. Twelve simulator frames matched the firmware framebuffer across valid and missing readings and both RPM edit states. A real probe has yet to be checked.
- The firmware now requires a fresh press after timeout or display recovery. Loss of a frame transfer or 250 ms without a fresh frame stops the run. [Read-only USB diagnostics](firmware.md#usb-status) report panel address, buttons, encoder detents, storage, timer and driver outputs.
- ESP-IDF 5.4 built the SuperMini image from `c6ba4a5` (254352 bytes) with `IDF_COMPONENT_MANAGER=1` for the pinned Espressif drivers. The image checksum and validation hash passed. Host tests passed for both pin maps. The optional DevKit profile built separately in `build-devkit/` and must stay off the SuperMini.
- Host C++ tests passed under AddressSanitizer and UndefinedBehaviorSanitizer. The USB reader passed unit tests and simulated serial checks, including restart, stalled timer, GPIO fault, OLED loss and counter rollover. The simulator passed the panel sequence, tap and hold gestures, reversal through zero and timeout. Only the USB bench results above describe checks on the physical board.

## Continue here

1. Use `./tools/device.sh monitor` for the [OLED and encoder test](wiring.md#oled-and-encoder-first). Check preset save/load after a power cycle.
2. When a temperature probe is available, check the reading and its response to gentle warming. The probe is optional.
3. With VMOT still off, check live edits, pause, stop from a submenu and automatic timeout. Verify no restart after power cycling.
4. Confirm the driver marking and [motor output labels](wiring.md#motor-leads) before connecting power. The user identified an A4988 but reported A1/A2 labels. Check for a DRV8825. Only on the A4988 should MS1, MS2 and MS3 all be high for 1/16 microstepping. Confirm step angle, winding pairs, current limit, logic levels, EN grounded and mechanical guarding. The defaults assume 1.8° and the pictured 2.42-inch SSD1309. Follow the [unloaded tests](wiring.md#driver-and-motor) with the wire removed.
