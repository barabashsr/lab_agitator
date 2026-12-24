# Lab agitator

ESP32-C3 SuperMini controller for a rotating steel wire, with a NEMA 17 stepper, STEP/DIR carrier, SSD1309 I²C OLED, rotary encoder and Start/Stop button.

- [OLED and encoder wiring](docs/wiring.md#oled-and-encoder-first) · [All connections and motor commissioning](docs/wiring.md#all-connections)
- [Controls, timer and presets](docs/controls.md)
- [Build, flash and test](docs/firmware.md)
- [Interactive simulator](docs/agitator.html) · [OLED preview](docs/oled.png)

The ESP-IDF 5.4 build defaults to a 1.8° motor and 1/16 microstepping. Confirm the carrier and motor before applying motor power. Start with the wire removed.

[Current status and next steps](docs/HANDOFF.md)
