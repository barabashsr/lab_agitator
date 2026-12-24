# Wiring and commissioning

Use the numbers printed on the **ESP32-C3 SuperMini**. They are GPIO numbers, independent of the order of the headers. Disconnect USB and motor power before rewiring. The [firmware configuration](../main/config.hpp) is the source of truth.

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
        6 ───────────────────── CLK / A
        7 ───────────────────── DT / B
       10 ───────────────────── SW
```

On a bare encoder, also connect the second switch terminal to GND. Check the [display voltage and I²C configuration](#display-and-controls) before connecting USB.

1. With the agitator firmware installed, connect USB. The OLED should show **STOPPED**, **0.0 RPM**, **00:00:00** and **CONTINUOUS**. Run [the USB idle check](firmware.md#usb-status) before touching the controls.
2. Click the encoder once. RPM should invert. Turn **three slow clicks clockwise**, about half a second apart. Expect **+0.3 RPM**. If the number decreases, check A/B. If it changes only every second click, check the detent setting in [config.hpp](../main/config.hpp).
3. Hold the encoder for just over two seconds and release. Expect **0.0 RPM** with editing closed. Turn one click clockwise to TIME, click once, turn two slow clicks clockwise and click again. Expect **00:00:10**.
4. To check storage, turn one more click to PRESETS. Click to browse, choose an **EMPTY** slot, click for options and click SAVE. Wait for SAVED. Unplug and reconnect USB. The main screen must start at zero. Load the same slot and check that ten seconds return with the controller stopped.

If the OLED is blank, run `./tools/device.sh monitor`. With `oled=offline` the controller ignores commands. Check power, common ground, SDA/SCL, pull-ups and interface selection with power disconnected. If an address appears, the module acknowledged a frame. Check its controller model, reset circuit and orientation. The `enc` count and `push` flag can help check the encoder independently.

## All connections

| SuperMini | Connection | Notes |
|---|---|---|
| 0 | OLED SDA | I²C data |
| 1 | OLED SCL or SCK | I²C clock, 400 kHz |
| 3 | Driver STEP | Rising edge, add 10 kΩ to ground to define idle during boot |
| 4 | Driver DIR | High requests CW, add 10 kΩ to ground for boot |
| 5 | Driver EN / ENABLE | Active low. Add 10 kΩ to 3V3 to keep disabled at reset |
| 6 | Encoder A / CLK | Internal pull-up |
| 7 | Encoder B / DT | Internal pull-up |
| 10 | Encoder SW | Normally open to GND |
| 20 / RX | Start/Stop | Separate normally open button to GND |
| 3V3 | Logic supply | Encoder module VCC, compatible OLED VCC, A4988 VDD |
| GND | Common return | Encoder common, buttons, OLED, driver logic and motor supply negative |

GPIO20 assumes a SuperMini using native USB on GPIO18/19. Avoid external UART traffic on RX. Leave strapping pins 2, 8 and 9 alone. A **DevKitM-1 with a USB-UART bridge** can instead use GPIO18 for Start/Stop with the optional build described in [firmware.md](firmware.md). Do not use that profile on the SuperMini.

## Display and controls

The supplied photo and schematic identify the 2.42-inch board as SSD1309. Check the actual board for I²C configuration. Its silkscreen lists R9/R10/R11/R12 for I²C and R8 for SPI. Use the four I²C connections by label. The pictured circuit provides a reset network and bus pull-ups. Verify the module supply rating and that idle SDA and SCL are at most 3.3 V before connecting them. Use 3.3 V VCC only on a module rated for it. If the panel requires a higher input supply, verify the logic rail or use an appropriate bidirectional level shifter. A bare bus needs pull-ups, typically 4.7 kΩ to 3V3. No GPIO is assigned to OLED reset.

Use the mechanical encoder common terminal and one side of each switch as ground. A bare encoder needs no VCC. Power a breakout with pull-ups from 3V3. Reverse A/B or change encoderSign if rotation is backwards.

## Driver and motor

Pololu style describes the form factor. Identify the chip and check pin labels before fitting the carrier. Use these settings only for the corresponding boards. H means 3.3 V logic, L means GND.

| Carrier | 1/16 mode in pin order | Other connections |
|---|---|---|
| [Pololu A4988](https://www.pololu.com/product/1182) | MS1 H, MS2 H, MS3 H | VDD to 3V3. Connect RST to SLP and ensure both high |
| [Pololu DRV8825](https://www.pololu.com/product/2133) | MODE0 L, MODE1 L, MODE2 H | RESET and SLEEP high. Leave FAULT open. No VDD input |

For another chip consult its carrier documentation. Confirm 3.3 V input compatibility, active-low enable and minimum pulse width. Do not apply 5 V to an ESP32 input. With motor power present and logic unpowered, the 3V3 pull-up cannot guarantee disable. Power logic first and remove motor power first.

1. With everything unpowered, identify winding pairs with a meter. Connect one winding to 1A/1B and the other to 2A/2B. Never connect or disconnect the motor under power.
2. Use a separate motor supply within carrier ratings at VMOT and motor GND. Keep motor current out of the ESP ground wiring. Fit a correctly polarized electrolytic capacitor of at least 47 µF close to VMOT/GND, rated above supply voltage with margin. Never feed VMOT into the SuperMini.
3. Set the current limit per the exact carrier instructions, sense resistor and motor phase rating. NEMA 17 specifies frame size. It does not determine the current or step angle. Check cooling and keep wiring clear of the rotating assembly.
4. Flash with motor power off. Confirm STOPPED and zero RPM. Test the encoder, timer, presets and button before enabling motor power.
5. Secure the unloaded motor with the wire removed. Set +1.0 RPM and 10 seconds. Apply driver power and press Start. Check direction, stop and automatic timeout. Repeat at negative speed. At 1 RPM and 3200 pulses per revolution the shaft should turn about 60° in 10 seconds, allowing for acceleration. Check a full minute for calibration.
6. Verify pause, power cycling, stop from a submenu and absence of unexpected restart. Remove power before fitting a secured, centered wire. Guard the rotating parts, secure the can and check clearance at the lowest speed. Stop if the wire whips or strikes the can. Provide an accessible hardware power cutoff. The software button is not an emergency stop.

See [Espressif GPIO notes](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-reference/peripherals/gpio.html) for pin restrictions.
