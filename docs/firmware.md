# Firmware, build and test

## Toolchain

The project uses native ESP-IDF 5.4 and C++ for ESP32-C3 and [XIAO ESP32-C6](#xiao-esp32-c6). The commands in this section build for C3. No Arduino, PlatformIO or external display library is required. The local SDK reports v5.4-dirty. It was used as found. Its RISC-V GCC is 14.2.0 and esptool is 4.11.0. The installed SDK lives in a sibling project. Run these commands from the repository root in a fresh shell on this Mac.

```bash
export IDF_COMPONENT_MANAGER=1
source ../esp/v5.4/esp-idf/export.sh
idf.py -G 'Unix Makefiles' build
```

When upgrading an older checkout, an existing `sdkconfig` may retain the old partition table, TLS, BLE and MQTT defaults. Generate a fresh configuration without overwriting the old one.

```bash
idf.py -G 'Unix Makefiles' -DSDKCONFIG="$PWD/build/sdkconfig-lab" -DAGITATOR_DEVKIT=OFF reconfigure build
```

Confirm `CONFIG_PARTITION_TABLE_FILENAME="partitions.csv"`, `CONFIG_MBEDTLS_HAVE_TIME_DATE=y`, `CONFIG_BT_NIMBLE_ENABLED=y` and `CONFIG_MQTT_TRANSPORT_WEBSOCKET_SECURE=y` in the active configuration. Use the same `-DSDKCONFIG` option on subsequent builds with this file.

The first build needs registry access for Espressif's [1-Wire bus](https://components.espressif.com/components/espressif/onewire_bus) and [DS18B20](https://components.espressif.com/components/espressif/ds18b20) drivers. Versions are pinned in [the component manifest](../main/idf_component.yml) and the [C3](../dependencies.lock) and [C6](../dependencies.esp32c6.lock) lock files. If your shell previously disabled the component manager, enable it as above and run `idf.py reconfigure` before building.

Unix Makefiles works with installed CMake and make without Ninja. On another computer source that installation's ESP-IDF 5.4 export script. The default [SuperMini wiring](wiring.md#all-connections) uses GPIO0/1 for the OLED, 3/4 for STEP/DIR, 5/6/7 and 10 for controls, and 20 for the optional probe. Check the wiring before replacing an older build, especially the new Start/Stop assignment on GPIO10.

The alternate DevKitM-1 build is only for a USB-UART bridge board. It retains SDA/SCL on 0/1, STEP/DIR/EN on 3/4/5, CLK/DT/SW on 6/7/10 and Start/Stop on 18. Probe support is off on that profile because the serial bridge uses GPIO20.

```bash
idf.py -B build-devkit -G 'Unix Makefiles' -DAGITATOR_DEVKIT=ON build
```

## XIAO ESP32-C6

Use the [Seeed XIAO wiring](wiring.md#seeed-xiao-esp32-c6). The project defaults to ESP32-C3. Keep the C6 configuration, target lock file and output separate from C3. Set `AGITATOR_EXTERNAL_ANTENNA` to `ON` **only with the 2.4 GHz antenna fitted**. Use `OFF` for the integrated antenna. Specify the flag again on later builds to avoid reusing the wrong CMake cache entry.

```bash
export IDF_COMPONENT_MANAGER=1
source ../esp/v5.4/esp-idf/export.sh
idf.py -B build-c6 -G 'Unix Makefiles' -DIDF_TARGET=esp32c6 \
  -DSDKCONFIG="$PWD/build-c6/sdkconfig" -DAGITATOR_DEVKIT=OFF \
  -DAGITATOR_EXTERNAL_ANTENNA=ON reconfigure build
```

With the other board off, VMOT disconnected and only the XIAO connected over USB, check the exact serial number and chip before flashing. The example uses the observed native USB port. Update it if it changes.

```bash
python -m serial.tools.list_ports -v
PORT=/dev/cu.usbmodem101
AGITATOR_CHIP=esp32c6 ./tools/device.sh check "$PORT"
AGITATOR_CHIP=esp32c6 AGITATOR_BUILD_DIR=build-c6 ./tools/device.sh flash "$PORT"
./tools/device.sh idle "$PORT"
```

The helper checks the build target before accessing the board for a flash. A first install writes bootloader, application and partition table. For this controller, the 4 MB flash layout matches the C3. Follow the [remote profile steps](remote.md#reproduce-the-installation) with `python tools/remote_profile.py --chip esp32c6 --port "$PORT"` on a replacement board. Use the existing protected credentials for Agitator 01. Provision only one active board per identity. For a private lab broker use `--chip esp32c6` with [provision.py](mqtt.md#provision-once-the-lab-is-ready) instead. Both provisioning tools default to C3.

The XIAO boot log identifies the selected antenna. Firmware powers the radio switch by driving GPIO3 low, waits 100 ms and sets GPIO14 high for U.FL or low for onboard. See [Seeed RF switching](https://wiki.seeedstudio.com/xiao_esp32c6_getting_started/). Leave both pins free of external wiring. If USB stays silent after verification, release BOOT, tap RESET and rerun the idle check. The C3 watchdog reset recovery below is specific to C3.

A bare XIAO can pass the USB idle test with `oled=offline` and zero pulses. This locks all motion. An already paired browser can provision Wi-Fi via Bluetooth. A new browser needs a working OLED to read the code. Presets, the last settings and Wi-Fi credentials live in local NVS. A server profile transfer leaves those records on the original board.

### Verify an interrupted transfer

Preserve the exact build directory used to flash. A rebuild can change the binary. Disconnect VMOT and the external supply, reconnect USB alone and confirm the serial number and port. The following check resets the XIAO and compares the bootloader, application and partition table with the local files. It does not write or erase flash. Expect three matching digests before checking idle.

```bash
AGITATOR_CHIP=esp32c6 AGITATOR_BUILD_DIR=build-c6 ./tools/device.sh verify "$PORT"
./tools/device.sh idle "$PORT"
```

For the SuperMini, select `AGITATOR_CHIP=esp32c3` and its own build directory. If any digest fails, keep motor power disconnected and confirm the target, port and build before retrying the flash.

## Flashing the SuperMini

Disconnect motor power and leave USB connected. The standard build produces a bootloader, partition table and app. The helper uses the default build directory. It selects a single Espressif native USB serial port by VID/PID, asks esptool to verify ESP32-C3 and checks that flash is at least 4 MB. A check can reset the chip. Only flash writes the board.

```bash
./tools/device.sh check
./tools/device.sh flash
```

If several boards are connected, specify the correct current port as the second argument, for example `./tools/device.sh flash /dev/cu.usbmodem1101`. The helper first looks in the active IDF Python environment, then the locally discovered Python 3.14 environment, then Python 3 on PATH. It expects esptool 4.x and pyserial.

The generated build/flash_args supplies the offsets. Bootloader starts at 0x0, partitions at 0x8000 and app at 0x10000. Flash uses DIO, 80 MHz, 4 MB and 460800 baud. The normal flash does not request a full erase. It replaces the existing bootloader, partition table and application. Existing data from an unrelated partition layout is not guaranteed to survive. No full erase is needed for routine updates.

**The first MQTT firmware upgrade needs the new partition table.** Use the full flash command above. The [layout](../partitions.csv) keeps the existing 24 KiB settings NVS at 0x9000, expands the factory app to 2 MiB and reserves a read-only 32 KiB `labnet` NVS at 0x3F8000. Routine firmware updates preserve both data partitions. The [optional USB provisioning procedure](mqtt.md#provision-once-the-lab-is-ready) writes network credentials separately. Leave it unconfigured for offline use.

If the USB port cannot open, close serial monitors and check the port with `python -m serial.tools.list_ports -v` in the IDF environment. A workspace sandbox may prohibit device access even when the port is visible. Run in an authorized local terminal or local Codex chat with command approval. For a bootloader connection failure, hold BOOT, tap RESET and release BOOT. Check the port again before retrying.

### Recovery if the native USB port opens but stays silent

On the first bench flash, automatic reset and a BOOT/RST attempt returned no serial data. With VMOT off, disconnect USB for five seconds. Hold BOOT while reconnecting USB, then release BOOT after two seconds. Check the new port and USB serial number. In the IDF shell, use esptool 4.x with `--before no_reset` to preserve this download session.

```bash
python -m serial.tools.list_ports -v
PORT=/dev/cu.usbmodem1101  # replace with the verified port
python -m esptool --chip esp32c3 --port "$PORT" --before no_reset --after no_reset --no-stub flash_id
```

Confirm ESP32-C3, the expected MAC and at least 4 MB of flash before writing. Run from the repository root.

```bash
(cd build && python -m esptool --chip esp32c3 --port "$PORT" -b 460800 --before no_reset --after hard_reset write_flash @flash_args)
```

If the write hashes passed but the board stays in `waiting for download`, leave BOOT released. The following verifies all three regions against the build and requests a watchdog reset to boot the app. It does not rewrite flash. Skip it if the app already booted.

```bash
(cd build && python -m esptool --chip esp32c3 --port "$PORT" -b 460800 --before no_reset --after watchdog_reset verify_flash @flash_args)
./tools/device.sh idle "$PORT"
```

## Implementation map

| File | Responsibility |
|---|---|
| [config.hpp](../main/config.hpp) | Pin assignments, polarity, encoder edges, motor scaling, ramp, OLED column offset |
| [control.hpp](../main/control.hpp) | Controller state, timer, presets menu, accelerated encoder, button debounce and hold |
| [heartbeat.hpp](../main/heartbeat.hpp) | Validate MQTT receipts and track server freshness separately from the STEP watchdog |
| [motion.hpp](../main/motion.hpp) | Signed speed ramp and fractional pulse accumulator |
| [display.hpp](../main/display.hpp) | Layout A, 5×7 glyphs, 128×64 one-bit page buffer |
| [temperature.cpp](../main/temperature.cpp) and [temperature.hpp](../main/temperature.hpp) | RMT 1-Wire task, sample validity and rounding |
| [main.cpp](../main/main.cpp) | GPIO, GPTimer interrupt, I²C display task, NVS and main loop |
| [telemetry.hpp](../main/telemetry.hpp) and [telemetry.cpp](../main/telemetry.cpp) | Snapshot encoding, Wi-Fi, SNTP, private MQTT or the WSS control profile |
| [direct.hpp](../main/direct.hpp) | Compact Bluetooth snapshot format |
| [pair_code.hpp](../main/pair_code.hpp) | One-time OLED code lifetime and connectivity indicator states |
| [pairing.cpp](../main/pairing.cpp) and [remote.hpp](../main/remote.hpp) | Always-available Web Bluetooth, Wi-Fi scanning, command parsing and execution guards |
| [provision.py](../tools/provision.py) | Validate and install network settings via USB or clear only the network partition |
| [sdkconfig.defaults](../sdkconfig.defaults) | 4 MB flash, 1 kHz RTOS tick and IRAM settings |
| [check.cpp](../tests/check.cpp) | Host-side tests of portable logic |

The default CPU frequency is 160 MHz with automatic power management disabled. The main loop polls the two push buttons about every millisecond. Button edges require 20 ms stability. Both buttons must be released after boot, timeout, loss of display or a controller watchdog stop. This prevents a press near expiry from starting another run when it finishes debouncing.

The [ESP32-C3 peripherals](https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32c3/api-reference/peripherals/index.html) do not include a PCNT pulse counter. An interrupt on each rising and falling edge of CLK or DT takes one simultaneous GPIO snapshot. The handler runs from internal RAM and queues up to 128 samples. The main loop decodes each transition in order. Opposite transitions cancel contact bounce. A change of both bits at once loses direction information, so the decoder starts a new sequence. If the queue fills, the loop clears the backlog and restarts from the current pins.

The SuperMini and XIAO profiles use two quadrature transitions per detent, calibrated with this encoder on the SuperMini. The DevKit profile retains four. Adjust edgesPerClick for a different encoder, encoderSign for knob direction or cwHigh for motor direction.

The separate run button pauses on the debounced down edge during PLAY. Only a short press that began in STOPPED or PAUSED on the main screen can start or resume on release. A two-second hold stops and clears progress, consuming the release. The run button has priority over the encoder. In PLAY a speed of zero ramps STEP frequency to zero without changing state, so the countdown or continuous clock still advances. An explicit pause freezes both clocks until resumed. See the [operator guide](controls.md#front-panel).

The display uses I²C0 at 400 kHz and probes 0x3C then 0x3D. A separate task receives the latest frame through a one-entry queue. Button events and complete detents request a new frame immediately. Otherwise the screen refreshes about every 60 ms. Rapid turns can produce several detents during one physical display transfer. Only a complete frame enables controls. A transfer failure or 250 ms without a fresh frame stops the run. Recovery leaves the controller stopped. Internal pull-ups keep an empty bus idle. A connected display needs suitable [I²C pull-ups](https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32c3/api-reference/peripherals/i2c.html). A responding address alone cannot identify the panel or prove it is visible. If shifted, verify the controller and columnOffset. The photographed SSD1309 is the target. The older yarobot_control_unit boot example uses SSD1306 at 0x3C and its S3 pin assignments do not apply. The 1.3-inch SH1106 alternative is unverified and has no dedicated profile.

## Temperature

The SuperMini and XIAO profiles expect one externally powered DS18B20. The RMT peripheral handles 1-Wire timing. A low-priority task requests a conversion about once per second. The driver's conversion delay and scratchpad CRC check run there, independent of input polling and STEP generation. The latest result passes through a one-entry queue. A failed conversion or read, an out-of-range value, or three seconds without an update clears the reading. The next valid sample restores it. Temperature has no control or shutdown function.

## USB status

After flashing, leave the motor power disconnected and the controls untouched. Run the idle check before editing any values. The monitor continues until Ctrl+C. Both commands accept an optional port and listen without requesting a reset.

```bash
./tools/device.sh idle
./tools/device.sh monitor
```

The idle check looks for at least four seconds of STOPPED status, stable settings, released switches, a working NVS handle, the configured EN mode, low STEP, no pulses since boot and a timer callback rate within 5% of 20 kHz. RPM and time must be zero unless the board reports a successful restore. A bare board can pass with `oled=offline`. With a panel fitted, also verify a stable `0x3C` or `0x3D` and inspect the screen.

A low-priority task prints status over the [ESP-IDF secondary console](https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32c3/api-guides/usb-serial-jtag-console.html) on input and state changes, every two seconds at rest and every second during a run. USB provides no commands to start or change motion. The queue retains only the newest report so a slow reader can miss intermediate events.

- `state`, `rpm`, `time` and `field` show controller state and displayed values. An asterisk marks editing. `oled` shows the address of the last successful frame or `offline`. `nvs` shows whether storage opened and `presets` counts valid slots.
- `restored=1` means startup found valid settings in `last`. `autosaves` counts successful automatic saves since boot. A minute with unchanged settings leaves the count alone.
- `temp_c=23.5` is a sample in degrees Celsius. `temp_c=NA` means no valid sample. The idle check allows an absent probe.
- `mqtt=unconfigured` means the network partition is blank and the radio stays off. `mqtt=pair` means the control profile is installed and has no saved Wi-Fi. Use [the same panel on Android](remote.md#pair-an-android-phone) at any time. A verified network connects immediately on later boots. See [WSS diagnostics](mqtt-control.md#investigate-a-dropout) for connection states and counters. The [private MQTT guide](mqtt.md) covers the separate publish-only profile.
- `enc` counts signed detents since boot, even without the display. `enc_bad` counts ambiguous two-bit jumps. `enc_drop` counts samples rejected by a full queue. Neither counter can detect a whole turn that produces no observed edges. `push` and `start` are 1 when pressed. A held button can remain physically pressed while its action is inhibited.
- `step` and `dir` sample GPIO levels. On the SuperMini and XIAO, `en=fixed` describes the intended EN-to-ground wiring. Firmware cannot read EN or cut winding current. Only the DevKit profile reads an EN output and expects `en=1` at rest. `ms` is uptime. `ticks` counts timer callbacks and `pulses` counts STEP commands issued by the interrupt. Both counters wrap at 2³². A pin sample cannot verify waveform timing or shaft motion.

The `agitator` NVS namespace holds manual slots `p1` through `p10` and a separate automatic record `last`. Each holds two signed 32-bit integers in order, speed in tenths of RPM and configured interval in seconds. Invalid length or out-of-range values are ignored. Startup reads `last` into the settings only. Run state, timer progress and unfinished time edits are never stored. NVS failure leaves normal operation available without persistent saving. The firmware does not automatically erase NVS.

Manual saves write the selected slot immediately. Beginning at 60 seconds of uptime, the controller compares its settings to the last successful automatic save once per minute. It sends a changed pair to a low-priority flash task. Successful writes advance the comparison baseline to that snapshot. A failed write shows SAVE ERROR and the next minute checks the current settings again. No automatic write occurs for unchanged settings or a moving countdown.

## Motion calibration

Default direct drive uses 200 full steps per revolution and 16 microsteps per step. A 0.9° motor instead requires 400 steps per revolution. Set stepsPerRev, microsteps and maxSpeed together in config.hpp. Set carrier jumpers physically to match. The static check limits pulse rate to less than half the timer tick frequency.

`STEP Hz = abs(RPM) × stepsPerRev × microsteps / 60`

| RPM | Expected average STEP frequency |
|---:|---:|
| 0.1 | 5.333 Hz |
| 1.0 | 53.333 Hz |
| 12.5 | 666.667 Hz |
| 99.9 | 5328 Hz |
| 150.0 | 8000 Hz |

GPTimer requests a 20 kHz interrupt. The accumulator emits a one-tick STEP pulse, nominally 50 µs high. Individual intervals are quantized to 50 µs. The direction output settles for 2 ms before pulses. The command ramps by 0.1 RPM every 5 ms, nominally 20 RPM/s. Normal stop, pause, zeroing and stop-before-load use the same ramp down. The local timer freezes on pause and resets on stop. During braking the reported state is `SLOWING` and `drive_tenths` is the current signed command to the pulse generator. All new operations except a stop are inhibited until zero. An active timed run limits its target to one tenth of RPM per 5 ms left, so it brakes in advance. Expiry is a hard cutoff even if a time edit leaves insufficient braking time. Loss of display and the watchdog cut pulses immediately. The SuperMini and XIAO harnesses keep the A4988 enabled even when the pulse watchdog trips. Shaft coast, missed steps, stalls and driver faults are not measured. The interrupt can also disable a nonzero pulse stream if the main loop stops updating for roughly 250 ms while interrupts continue. These software checks cannot replace a hardware cutoff.

## Reproducible checks

```bash
clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -Imain tests/check.cpp -o /tmp/check-agitator
/tmp/check-agitator
clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -Imain -DAGITATOR_XIAO_C6 tests/check.cpp -o /tmp/check-agitator-c6
/tmp/check-agitator-c6
bash -n tools/device.sh
python -m unittest discover -s tests
node tests/simulator.js
python -m esptool --chip esp32c3 image_info build/lab_agitator.bin
```

Host checks exercise signed speeds, acceleration through zero, exact simulated pulse counts over a minute, button holds, quadrature bounce, timed and continuous operation, pause, live edits, preset actions and framebuffer rendering. They do not measure interrupt jitter, electrical timing, actual flash persistence or mechanical performance. Complete the [bench checklist](wiring.md) after uploading.

In an activated IDF shell, the Python tests also check provisioning against simulated USB devices with different partition tables. Run the separate [loopback MQTT test](mqtt.md#test-without-a-board) to verify the sample data, TLS identities, access rules and offline will.
