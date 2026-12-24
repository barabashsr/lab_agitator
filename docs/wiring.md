# Wiring and commissioning

Use the numbers printed on the **ESP32-C3 SuperMini**. They are GPIO numbers, independent of the order of the headers. Disconnect USB and motor power before rewiring. The [firmware configuration](../main/config.hpp) is the source of truth.

## All connections

| GPIO0–4 side | Device | Opposite side | Device |
|---|---|---|---|
| 0 | OLED SDA | 5 | Encoder CLK |
| 1 | OLED SCL / SCK | 6 | Encoder DT |
| 2 | Leave free for boot | 7 | Encoder SW |
| 3 | A4988 STEP | 8, 9 | Leave free for boot |
| 4 | A4988 DIR | 10 | Start/Stop button |
| | | 20 / RX | DS18B20 DQ |
| | | 21 / TX | Leave free for serial output |

**If you used the earlier wiring, move encoder SW from GPIO10 to GPIO7 before testing.** GPIO10 now starts and stops the motor. Move CLK from 6 to 5, DT from 7 to 6 and the Start/Stop button from 20 to 10. OLED, STEP and DIR keep their original pins.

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

1. With the agitator firmware installed, connect USB. The OLED should show **STOPPED**, **0.0 RPM**, **00:00:00** and **CONTINUOUS**. Run [the USB idle check](firmware.md#usb-status) before touching the controls.
2. Click the encoder once. RPM should invert. Turn **three slow clicks clockwise**, about half a second apart. Expect **+0.3 RPM**. If the number decreases, check A/B. If it changes only every second click, check the detent setting in [config.hpp](../main/config.hpp).
3. Hold the encoder for just over two seconds and release. Expect **0.0 RPM** with editing closed. Turn one click clockwise to TIME, click once, turn two slow clicks clockwise and click again. Expect **00:00:10**.
4. To check storage, turn one more click to PRESETS. Click to browse, choose an **EMPTY** slot, click for options and click SAVE. Wait for SAVED. Unplug and reconnect USB. The main screen must start at zero. Load the same slot and check that ten seconds return with the controller stopped.

If the OLED is blank, run `./tools/device.sh monitor`. With `oled=offline` the controller ignores commands. Check power, common ground, SDA/SCL, pull-ups and interface selection with power disconnected. If an address appears, the module acknowledged a frame. Check its controller model, reset circuit and orientation. The `enc` count and `push` flag can help check the encoder independently.

## DS18B20 temperature probe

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

## Driver and motor

The selected carrier is an **A4988**. Check its labels and orientation against the [Pololu A4988 wiring and current limit guide](https://www.pololu.com/product/1182) before fitting it.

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

1. With everything unpowered, identify winding pairs with a meter. Connect one winding to 1A/1B and the other to 2A/2B. Never connect or disconnect the motor under power.
2. Use a separate motor supply within carrier ratings at VMOT and motor GND. Keep motor current out of the ESP ground wiring. Fit a correctly polarized electrolytic capacitor of at least 47 µF close to VMOT/GND, rated above supply voltage with margin. Never feed VMOT into the SuperMini.
3. Set the current limit per the exact carrier instructions, sense resistor and motor phase rating. NEMA 17 specifies frame size. It does not determine the current or step angle. Check cooling and keep wiring clear of the rotating assembly.
4. Flash with motor power off. Confirm STOPPED and zero RPM. Test the encoder, timer, presets and button before enabling motor power.
5. Secure the unloaded motor with the wire removed. Set +1.0 RPM and 10 seconds. Apply driver power and press Start. Check direction, stop and automatic timeout. Repeat at negative speed. At 1 RPM and 3200 pulses per revolution the shaft should turn about 60° in 10 seconds, allowing for acceleration. Check a full minute for calibration.
6. Verify pause and stop from a submenu. With VMOT off, power-cycle USB and check for no unexpected restart. Remove power before fitting a secured, centered wire. Guard the rotating parts, secure the can and check clearance at the lowest speed. Stop if the wire whips or strikes the can. Provide an accessible hardware power cutoff. The software button is not an emergency stop.

See [Espressif GPIO notes](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-reference/peripherals/gpio.html) for pin restrictions.
