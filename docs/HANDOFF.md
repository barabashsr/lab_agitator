# Lab agitator handoff

## Current state

**Firmware `4370f80` flashed and booted on USB with motor power off.** The SuperMini on `/dev/cu.usbmodem1101` identified as an ESP32-C3 QFN32 revision 0.4 with 4 MB XMC flash and a 40 MHz crystal. The USB serial number matched the hardware address. The first flash required [manual USB download mode](firmware.md#recovery-if-the-native-usb-port-opens-but-stays-silent). All three region digests matched, and a watchdog reset booted the app from flash.

The user reported that the motor worked on `c6ba4a5`. The presets and encoder updates were tested over USB with VMOT off.

## USB bench results

- Firmware `b0380ed` started STOPPED at zero RPM and zero time. OLED transfers passed at 0x3C. NVS opened with zero presets. The DS18B20 is absent as expected (`temp_c=NA`). The idle test saw 80000 timer callbacks over four seconds, low STEP and zero pulses.
- The encoder button selected RPM editing. Clockwise turned positive. With the original four-transition decoder, six physical clicks changed +0.3 to +0.6 RPM. The SuperMini setting was changed to two transitions per click. The calibrated build was flashed to the application partition. The bootloader, application and partition table all matched on readback. The idle test passed again.
- On the calibrated build, slow clockwise and counterclockwise turns registered 0.1 RPM steps in both directions. A press at 85893 ms cleared −0.5 RPM and exited the editor at 87893 ms, exactly two seconds later. The rapid-turn speed increment also engaged.
- On `9a252a9` with motor power off, Start/Stop on GPIO10 was detected. Repeated starts at 0 RPM showed SET RPM and produced no pulses. At +0.5 RPM and 00:10:30, PLAY counted down. The pulse counter advanced by 240 commands over nine steady seconds (26.67 Hz). A manual stop at 26.624 seconds restored 00:10:30, STEP low, 709 total commands. These are firmware counts. Electrical timing and shaft motion remain unmeasured.
- Opening the old USB monitor reset the board. The corrected monitor preserved +0.6 RPM, edit mode and running uptime across two reconnects. Keep VMOT off during setup.
- On `c6ba4a5` the application was updated at 0x10000. All three digests matched before the watchdog reset. macOS reported a disconnected port during reset. The board reappeared and passed the idle check with 80000 ticks over four seconds, OLED 0x3C, zero pulses and no probe. The user reported the OLED froze progress on pause, stayed in PLAY at zero speed and reset on hold. The USB capture showed only idle before disconnection.
- On `1b53f40` the app was flashed at 0x10000 and all three region digests matched. The board passed the idle check with OLED 0x3C and both existing presets intact. The user confirmed LOAD was visible. USB showed −21.9 RPM and 00:06:50 after loading with zero pulses.
- At 60002 ms the first automatic settings save succeeded. During PLAY, the countdown crossed the next minute check from 00:05:56 to 00:05:55 while `autosaves=1` remained unchanged. The pulse counter advanced by 1168 per second at steady speed. A tap paused at 00:05:51 and 69152 commands. Resuming continued the countdown.
- The user selected STOP+LOAD while paused with 00:05:45 left. The controller returned to STOPPED with the full 00:06:50 and the pulse count remained at 74438. A watchdog reset without reflashing restored −21.9 RPM and 00:06:50 from NVS. USB showed `restored=1 autosaves=0`, two presets, STOPPED, zero pulses and OLED 0x3C. The idle check passed. A full power disconnection was not needed for this reset test.
- The user reported occasional missed turns. On `1b53f40`, a 12-click clockwise test counted 12. That build already ran at 160 MHz with automatic power management disabled. On `4370f80`, both encoder channels use interrupts and input events request an immediate OLED refresh. The [encoder check](wiring.md#checking-for-skipped-clicks) uses the USB counters `enc`, `enc_bad` and `enc_drop`. All three flash regions matched. The idle check passed with −21.9 RPM, 00:06:50, both presets, zero pulses and no encoder errors.
- On the same boot, the USB monitor reconnected partway through the return turn. It captured seven consecutive counterclockwise detents from `enc=8` to `enc=1`. Every reported selection matched the count. Both `enc_bad` and `enc_drop` stayed at zero. The controller stayed STOPPED with zero motor pulses. The final count was one above the original zero. The clockwise leg and reversal were outside the capture, so the cause of the difference is unknown.

## Wiring

The [grouped SuperMini pinout](wiring.md#all-connections) uses OLED SDA/SCL on 0/1, A4988 STEP/DIR on 3/4, encoder CLK/DT/SW on 5/6/7, Start/Stop on 10 and an optional three-wire DS18B20 on 20 (RX). **Check that SW has moved off GPIO10.** Disconnect EN from GPIO2 and remove its pull-up. Wire A4988 EN to logic GND. The motor can hold current at rest. Keep VMOT disconnected during USB setup. Do not start the motor remotely.

## Implementation and checks

- [Layout A](controls.md) uses signed RPM first, live speed and time edits, two-second encoder reset, countdown, continuous mode and five NVS presets. [Simulator](agitator.html) · [Screens](oled.png).
- Tap the separate button to start, pause or resume. Hold for two seconds to stop and restore the configured time. During PLAY, zero RPM cuts STEP pulses while time continues. Moving away from zero automatically restores the pulse train. An explicit pause survives speed edits.
- [Remembered settings](controls.md#remembering-settings) use a separate NVS record. LOAD appears for occupied slots in all states. A running or paused session requires STOP+LOAD to discard progress. The simulator matched 45 preset and confirmation frames. Keep English labels with the built-in bitmap font, which lacks Cyrillic.
- The optional [DS18B20](wiring.md#ds18b20-temperature-probe) uses a 4.7 kΩ pull-up from DQ to 3V3. It reports °C below RPM and as `temp_c` over USB. No thermal interlock is implemented. An absent probe leaves the rest of the controller usable. Twelve simulator frames matched the firmware framebuffer across valid and missing readings and both RPM edit states. A real probe has yet to be checked.
- The firmware now requires a fresh press after timeout or display recovery. Loss of a frame transfer or 250 ms without a fresh frame stops the run. [Read-only USB diagnostics](firmware.md#usb-status) report panel address, buttons, encoder detents, storage, timer and driver outputs.
- ESP-IDF 5.4 built the SuperMini image from `4370f80` (257456 bytes) with `IDF_COMPONENT_MANAGER=1` for the pinned Espressif drivers. The image checksum and validation hash passed. Host tests passed for both pin maps. The optional DevKit profile built separately in `build-devkit/` and must stay off the SuperMini.
- Host C++ tests passed under AddressSanitizer and UndefinedBehaviorSanitizer. The USB reader passed unit tests and simulated serial checks, including restart, stalled timer, GPIO fault, OLED loss and counter rollover. The simulator passed the panel sequence, tap and hold gestures, reversal through zero and timeout. Only the USB bench results above describe checks on the physical board.

## Continue here

1. The user deferred further encoder testing. If missed turns recur, start USB monitoring before the [12-click check in each direction](wiring.md#checking-for-skipped-clicks) and record the initial, turnaround and final counts.
2. When a temperature probe is available, check the reading and its response to gentle warming. The probe is optional.
3. With VMOT still off, check automatic timeout and live edits on this build. The button and preset tests above were performed with USB only.
4. The user confirmed [1A, 1B, 2A and 2B motor outputs](wiring.md#motor-leads), consistent with the reported A4988. Set MS1, MS2 and MS3 high for 1/16 microstepping. Check the [motor supply and capacitor](wiring.md#choosing-a-motor-supply), step angle, winding pairs, current limit, logic levels, EN grounded and mechanical guarding. The defaults assume 1.8° and the pictured 2.42-inch SSD1309. Follow the [unloaded tests](wiring.md#driver-and-motor) with the wire removed.
