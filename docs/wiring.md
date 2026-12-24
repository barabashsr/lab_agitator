# Wiring and commissioning

Disconnect USB and motor power before rewiring. The [firmware configuration](../main/config.hpp) is the source of truth.

## Seeed XIAO ESP32-C6

**Use the D labels on this board.** Its pad order and GPIO mapping differ from the [C3 SuperMini](#all-connections). The XIAO has an active antenna switch on GPIO3 and GPIO14. The firmware reserves both. The table follows the [Seeed header map and antenna instructions](https://wiki.seeedstudio.com/xiao_esp32c6_getting_started/).

| XIAO pad | GPIO | Connection | Old C3 GPIO |
|---|---:|---|---:|
| D10 | 18 | A4988 DIR, 10 kΩ to ground | 4 |
| D9 | 20 | A4988 STEP, 10 kΩ to ground | 3 |
| D8 | 19 | OLED SDA | 0 |
| D7 | 17 | OLED SCL / SCK | 1 |
| D0 | 0 | Encoder CLK / A | 5 |
| D1 | 1 | Encoder DT / B | 6 |
| D2 | 2 | Encoder SW to GND | 7 |
| D3 | 21 | Optional DS18B20 DQ, 4.7 kΩ to 3V3 | 20 |
| D4 | 22 | Spare | — |
| D5 | 23 | Start/Stop button to GND | 10 |
| D6 | 16 | Leave UART TX free | — |

**Transferring the existing harness.** With all power disconnected, align the 5V, GND and 3V3 labels and check both rows against the table. The XIAO has seven positions on each side. If the rows line up with the [SuperMini headers](https://www.makerguides.com/wp-content/uploads/2025/04/ESP32-C3-SuperMini-Manual.pdf#page=2), move only the OLED SDA wire from the old GPIO0 position to the formerly empty GPIO2 position (XIAO D8). SCL stays in the old GPIO1 position (D7). Leave the two unmatched end positions empty. If a probe is installed, move its data wire and pull-up to D3. Leave D6 free. D7 supplies the I²C clock, so keep external serial devices disconnected and use USB for diagnostics.

Use 3V3 for compatible logic modules and a common ground. The three encoder inputs and Start/Stop use internal pull-ups. Follow the [A4988 connections](#a4988-connections) for the supply, EN, microsteps, RESET and SLEEP. Keep EN grounded. Route the optional probe's VDD to 3V3 and GND to common ground.

1. With power off, fit a 2.4 GHz antenna to U.FL for the external build. The [build option](firmware.md#xiao-esp32-c6) selects the RF path. The default uses the ceramic antenna. Switching antennas requires no changes to signal wiring.
2. Keep the C3 off. Power the bare XIAO by USB only. An existing paired phone can [set Wi-Fi](remote.md#choose-a-wi-fi-network) even before connecting the OLED. The panel should show **Сервер** and **Нет экрана**. Motion stays locked until a display responds.
3. Disconnect USB before adding the OLED, then test on USB with VMOT off. Confirm STOPPED and zero STEP pulses. Repeat with the encoder and button using the [bench checks](#oled-and-encoder-first). Use the XIAO pads above in place of the C3 diagram.
4. Only after these checks, follow the [driver and motor](#driver-and-motor) procedure. A new board starts with its own NVS settings and empty presets. Check speed and duration before the first run.

## All connections

**ESP32-C3 SuperMini only.** Use GPIO numbers printed on the headers. XIAO users should follow the [D pin map](#seeed-xiao-esp32-c6) above.

| GPIO0–4 side | Device | Opposite side | Device |
|---|---|---|---|
| 0 | OLED SDA | 5 | Encoder CLK |
| 1 | OLED SCL / SCK | 6 | Encoder DT |
| 2 | Leave free for boot | 7 | Encoder SW |
| 3 | A4988 STEP | 8, 9 | Leave free for boot |
| 4 | A4988 DIR | 10 | Start/Stop button |
| | | 20 / RX | DS18B20 DQ |
| | | 21 / TX | Leave free for serial output |

**If you used the earlier wiring, move encoder SW from GPIO10 to GPIO7 before testing.** GPIO10 now controls the run. Move CLK from 6 to 5, DT from 7 to 6 and the Start/Stop button from 20 to 10. OLED, STEP and DIR keep their original pins.

- **A4988 EN goes to driver logic GND.** Disconnect the old EN wire from the ESP32 and remove its pull-up first. Leave GPIO2 and the SuperMini reset pin alone. The driver [enables the motor outputs with EN low](https://www.allegromicro.com/-/media/files/datasheets/a4988-datasheet.pdf).
- **GPIO3 and GPIO4** each need a separate 10 kΩ resistor to GND for defined STEP and DIR levels at boot.
- **GPIO5, GPIO6, GPIO7 and GPIO10** have internal pull-ups. Connect the separate normally open Start/Stop button between GPIO10 and GND. Leave GPIO10 open if the button is absent.
- **3V3 and GND** supply compatible logic modules. Join the encoder, switches, OLED, driver logic and motor supply grounds. Keep motor current out of the SuperMini ground wiring. Leave GPIO18/19 for native USB.

The optional [DevKitM-1 build](firmware.md#toolchain) has its own pin map. Use the SuperMini build with this wiring.

## OLED and encoder first

Leave the driver, motor supply and Start/Stop disconnected for this check. Follow the labels on each module. Pin order varies.

```text
SuperMini                       I²C OLED
      GND ───────────────────── GND
      3V3 ───────────────────── VCC  (3.3 V compatible module only)
        0 ───────────────────── SDA
        1 ───────────────────── SCL / SCK

SuperMini                       Encoder
      GND ───────────────────── GND / common
      3V3 ───────────────────── + / VCC  (breakout only)
        5 ───────────────────── CLK / A
        6 ───────────────────── DT / B
        7 ───────────────────── SW
```

On a bare encoder, also connect the second switch terminal to GND. Check the [display voltage and I²C configuration](#display-and-controls) before connecting USB.

1. With the agitator firmware installed, connect USB. The OLED should show **STOPPED** with the last automatically saved settings, or zero speed and time on first boot. Run [the USB idle check](firmware.md#usb-status) before touching the controls. For this test, reset any nonzero RPM and TIME by selecting each row and holding the encoder for two seconds. Return to RPM.
2. Click the encoder once. RPM should invert. Turn **three slow clicks clockwise**, about half a second apart. Expect **+0.3 RPM**. If the number decreases, check A/B. If it changes only every second click, check the detent setting in [config.hpp](../main/config.hpp).
3. Hold the encoder for just over two seconds and release. Expect **0.0 RPM** with editing closed. Turn one click clockwise to TIME, click once, turn two slow clicks clockwise and click again. Expect **00:00:10**.
4. To check storage, turn one more click to PRESETS. Click to browse, choose an **EMPTY** slot, click for options and click SAVE. Wait for SAVED. Clear TIME, return to that slot and click LOAD. Check that ten seconds return with the controller stopped.
5. To test automatic saving, set a distinct RPM. Watch `autosaves` in the USB monitor. It should increment on the next minute of uptime and stay unchanged after another minute without edits. Reconnect USB. Confirm STOPPED, the same RPM and full interval, `restored=1` and zero pulses.

If the OLED is blank, run `./tools/device.sh monitor`. With `oled=offline` the controller ignores commands. Check power, common ground, SDA/SCL, pull-ups and interface selection with power disconnected. If an address appears, the module acknowledged a frame. Check its controller model, reset circuit and orientation. The `enc` count and `push` flag can help check the encoder independently.

### Checking for skipped clicks

With VMOT off, leave STOPPED on the main screen without editing. Run `./tools/device.sh monitor` and note `enc`. Turn 12 clicks clockwise, pause to check the count, then turn 12 clicks back. Expect the count to increase by 12 and return to the original value. Try both slow and brisk turns. This avoids RPM acceleration and leaves saved settings alone. If `enc_bad` rises, check the CLK, DT and ground connections with power disconnected. If `enc_drop` rises, the input queue filled. Report both counters and the actual click count.

## DS18B20 temperature probe

The diagram uses the C3 pin. For XIAO connect DQ to **D3 / GPIO21**.

Use **one three-wire DS18B20**. Follow the probe's own pin labels or cable documentation. Wire colours vary. Disconnect USB and motor power first.

```text
SuperMini                       DS18B20
      3V3 ─────────┬─────────── VDD
                   │
                 4.7 kΩ
                   │
  20 / RX ─────────┴─────────── DQ
      GND ───────────────────── GND
```

The resistor goes between DQ and 3V3. If the module has a suitable pull-up already, use that one. Do not pull DQ up to 5 V or use parasite power. See the [DS18B20 datasheet](https://www.analog.com/media/en/technical-documentation/data-sheets/ds18b20.pdf). GPIO20 is available on this native USB SuperMini. Remove any old Start/Stop wiring from GPIO20 and do not attach an external UART there.

With VMOT disconnected, reconnect USB and allow a few seconds. Check the reading below RPM against `temp_c` in [the USB monitor](firmware.md#usb-status). Warm the probe gently in your hand. Both readings should rise. If the display stays at `--.-°C` and USB reports `temp_c=NA`, power down and check VDD, GND, DQ and the pull-up. A missing probe does not prevent operation.

## Display and controls

The supplied photo and schematic identify the 2.42-inch board as SSD1309. Check the actual board for I²C configuration. Its silkscreen lists R9/R10/R11/R12 for I²C and R8 for SPI. Use the four I²C connections by label. The pictured circuit provides a reset network and bus pull-ups. Verify the module supply rating and that idle SDA and SCL are at most 3.3 V before connecting them. Use 3.3 V VCC only on a module rated for it. If the panel requires a higher input supply, verify the logic rail or use an appropriate bidirectional level shifter. A bare bus needs pull-ups, typically 4.7 kΩ to 3V3. No GPIO is assigned to OLED reset.

Use the mechanical encoder common terminal and one side of each switch as ground. A bare encoder needs no VCC. Power a breakout with pull-ups from 3V3. Reverse A/B or change encoderSign if rotation is backwards.

## Run button test

With power disconnected, connect the separate button between GND and **D5 on the XIAO** or **GPIO10 on the SuperMini**. Reconnect USB only and leave VMOT disconnected. Use [the monitor](firmware.md#usb-status) to check pulse counts.

1. Set +0.1 RPM and 00:00:30. Tap to start. Tap again after a few seconds. PAUSED should freeze the timer, the bar and the pulse count.
2. Tap to resume. Edit RPM down to 0.0 and wait three seconds. PLAY should stay visible, the timer should count down and the pulse count should stay fixed.
3. Turn one more click to −0.1 RPM. The pulse count should increase again with the opposite DIR level. Hold the separate button for just over two seconds to restore STOPPED and 00:00:30.

## Driver and motor

The project targets an **A4988**. Check the chip marking and carrier orientation against the [Pololu A4988 wiring and current limit guide](https://www.pololu.com/product/1182) before fitting it.

### Motor leads

**Disconnect VMOT and USB and let the supply discharge before touching the leads.** Connecting or disconnecting a motor under power can destroy the driver. The fitted board has 1A, 1B, 2A and 2B labels. Use the middle column and follow the printed labels regardless of pin order.

| StepperOnline lead | Outputs marked 1A, 1B, 2A, 2B | Outputs marked A1, A2, B1, B2 |
|---|---|---|
| A+ | 1A | A1 |
| A− | 1B | A2 |
| B+ | 2A | B1 |
| B− | 2B | B2 |

With the motor unplugged, a meter should show low resistance across A+ and A−, and across B+ and B−. The two coils should be electrically isolated. All four wires go to driver outputs. If the direction is reversed during the unloaded test, power down and swap the two ends of just one coil. See [StepperOnline's wiring guide](https://help.omc-stepperonline.com/hc/s/articles/stepper-motor-wire-sequence) and [Pololu's direction guidance](https://forum.pololu.com/t/wiring-discrepancy/16992).

**Confirm the driver model before applying power.** A1/A2 and B1/B2 labels are common on [DRV8825 carriers](https://www.pololu.com/product/2133). On that carrier, the A4988 VDD position is FAULT, the current limit calculation differs and 1/16 stepping requires MODE0/1/2 low, low, high. All high would select 1/32 and halve the expected shaft speed with this firmware.

### Choosing a motor supply

Start with **regulated 12 V DC** for the unloaded agitator test if both supplies are available. **24 V DC** also falls within the [Pololu A4988 carrier's 8–35 V motor supply range](https://www.pololu.com/product/1182). Check the ratings of the actual carrier and its capacitors. Higher voltage can help the motor maintain torque at higher speeds. At low speed, 12 V gives more headroom for supply spikes.

Connect the motor supply only to VMOT and motor GND. Keep VDD at 3.3 V and the controller on USB. Use short power leads and fit a polarized electrolytic close to the driver, positive to VMOT and negative to motor GND. Pololu recommends at least 47 µF even at 12 V. A 100 µF, 50 V capacitor is a practical choice for either supply. Set the current limit for the motor and carrier before the first powered run.

### A4988 connections

On the XIAO, replace SuperMini 3 and 4 below with **D9 and D10** respectively.

```text
SuperMini                       A4988
      GND ───────────────────── EN (always enabled)
        3 ─────────┬─────────── STEP
      GND ── 10 kΩ ┘
        4 ─────────┬─────────── DIR
      GND ── 10 kΩ ┘
      3V3 ───────────────────── VDD, MS1, MS2, MS3  (1/16)
      GND ───────────────────── logic GND
```

Connect RST to SLP and ensure both are high. With power off, verify continuity from EN to driver logic GND. With USB only, verify STEP is low at rest. The firmware counts rising edges and requests CW with DIR high.

**The motor can pull into position as soon as VMOT is applied.** Stop, Pause, timeout, reset and software faults cannot remove winding current. Check the current limit and cooling for continuous holding, including while idle. Provide an accessible hardware cutoff for VMOT. Power logic first and remove motor power first. Never apply 5 V to an ESP32 input.

1. With everything unpowered, connect both [motor winding pairs](#motor-leads).
2. Wire the [motor supply and capacitor](#choosing-a-motor-supply). Keep motor current out of the ESP ground wiring.
3. Set the current limit per the exact carrier instructions, sense resistor and motor phase rating. NEMA 17 specifies frame size. It does not determine the current or step angle. Check cooling and keep wiring clear of the rotating assembly.
4. Flash with motor power off. Confirm STOPPED and zero pulses. Check the restored settings and test the encoder, timer, presets and button before enabling motor power.
5. Secure the unloaded motor with the wire removed. Set +1.0 RPM and 10 seconds. Apply driver power and press Start. Check direction, stop and automatic timeout. Repeat at negative speed. At 1 RPM and 3200 pulses per revolution the shaft should turn about 60° in 10 seconds, allowing for acceleration. Check a full minute for calibration.
6. Verify pause and stop from a submenu. With VMOT off, power-cycle USB and check for no unexpected restart. Remove power before fitting a secured, centered wire. Guard the rotating parts, secure the can and check clearance at the lowest speed. Stop if the wire whips or strikes the can. Provide an accessible hardware power cutoff. The software button is not an emergency stop.

See [Espressif GPIO notes](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-reference/peripherals/gpio.html) for pin restrictions.
