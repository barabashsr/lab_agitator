# Lab agitator

ESP32-C3 SuperMini controller for a rotating steel wire, with a NEMA 17 stepper, A4988 driver, SSD1309 I²C OLED, rotary encoder, Start/Stop button and optional DS18B20 temperature probe.

- [OLED and encoder wiring](docs/wiring.md#oled-and-encoder-first) · [All connections and motor commissioning](docs/wiring.md#all-connections)
- [StepperOnline motor leads and driver labels](docs/wiring.md#motor-leads)
- [Three-wire DS18B20 on GPIO20](docs/wiring.md#ds18b20-temperature-probe)
- [Controls, timer and presets](docs/controls.md)
- [Build, flash and test](docs/firmware.md)
- [Remote control panel](https://frigate.polzaoil.ru:5443/agitator/) · [Pair a phone](docs/remote.md#pair-an-android-phone) · [Direct Bluetooth control](docs/remote.md#control-over-bluetooth) · [Scan for Wi-Fi](docs/remote.md#choose-a-wi-fi-network)
- [Optional private MQTT telemetry and USB setup](docs/mqtt.md) · [Five example messages](docs/examples/agitator-v1.ndjson)
- [Architect handoff for the dedicated 4 GB Mercury lab server](docs/LAB_ARCHITECT_HANDOFF.md)
- [Interactive simulator](docs/agitator.html) · [OLED preview](docs/oled.png)

The ESP-IDF 5.4 build defaults to a 1.8° motor and 1/16 microstepping. With A4988 EN grounded, even a stopped motor can draw current and heat up. Confirm the current limit and cooling before applying motor power. Start with the wire removed.

[Current status and next steps](docs/HANDOFF.md)
