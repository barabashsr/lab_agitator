# Lab agitator

Seeed XIAO ESP32-C6 or ESP32-C3 SuperMini controller for a rotating steel wire, with a NEMA 17 stepper, A4988 driver, SSD1309 I²C OLED, rotary encoder, Start/Stop button and optional DS18B20 temperature probe.

- **[XIAO ESP32-C6 wiring and antenna](docs/wiring.md#seeed-xiao-esp32-c6)** · [Build and flash the XIAO](docs/firmware.md#xiao-esp32-c6)
- ESP32-C3 SuperMini · [OLED and encoder wiring](docs/wiring.md#oled-and-encoder-first) · [All connections and motor commissioning](docs/wiring.md#all-connections)
- [StepperOnline motor leads and driver labels](docs/wiring.md#motor-leads)
- [Three-wire DS18B20](docs/wiring.md#ds18b20-temperature-probe)
- [Controls, timer and presets](docs/controls.md)
- [Build, flash and test](docs/firmware.md)
- [Remote control panel](https://lab.polzaoil.ru:5443/agitator/) · [Install separately from Frigate](docs/remote.md#install-on-android) · [Pair a phone](docs/remote.md#pair-an-android-phone) · [Direct Bluetooth control](docs/remote.md#control-over-bluetooth) · [Scan for Wi-Fi](docs/remote.md#choose-a-wi-fi-network)
- [Live MQTT over WSS, commands and return heartbeats](docs/mqtt-control.md) · [Troubleshooting a dropout](docs/mqtt-control.md#investigate-a-dropout)
- [Optional private MQTT telemetry and USB setup](docs/mqtt.md) · [Five example messages](docs/examples/agitator-v1.ndjson)
- [Architect handoff for the dedicated 4 GB Mercury lab server](docs/LAB_ARCHITECT_HANDOFF.md)
- [Interactive simulator](docs/agitator.html) · [OLED preview](docs/oled.png)

**One controller at a time.** The replacement XIAO and the original SuperMini share the Agitator 01 identity. Leave the other board unpowered. Their GPIO assignments differ.

Speed is adjustable from −150.0 to +150.0 RPM. Normal stops and pauses ramp down for up to about 7.5 seconds. Check the [braking and timer behavior](docs/controls.md#speed-and-timer) before testing.

The ESP-IDF 5.4 build defaults to a 1.8° motor and 1/16 microstepping. With A4988 EN grounded, even a stopped motor can draw current and heat up. Confirm the current limit and cooling before applying motor power. Start with the wire removed.

[Current status and next steps](docs/HANDOFF.md)
