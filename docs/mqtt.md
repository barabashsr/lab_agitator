# Agitator MQTT v1 • private telemetry profile

This profile publishes observations to the lab's own broker with no subscriptions or remote control. For the deployed video server integration, use the [WSS MQTT contract](mqtt-control.md) and [BLE instructions](remote.md). The panel works without a network. An empty `labnet` partition leaves Wi-Fi off and shows `mqtt=unconfigured` on USB.

For the receiving project see the [architect handoff](LAB_ARCHITECT_HANDOFF.md). Start with the [five sample messages](examples/agitator-v1.ndjson) if no hardware is available.

## Wire contract

The default ID is `agitator-01`. Use a unique ID matching `^[a-z0-9_-]{1,32}$` for the MQTT client ID, topic segment, payload device and client certificate Common Name.

| Topic for this ID | Payload | Delivery |
|---|---|---|
| `lab/v1/agitator/agitator-01/state` | One UTF-8 JSON object | QoS 0, never retained. About once per second and on run state transitions |
| `lab/v1/agitator/agitator-01/availability` | Plain text `online` on connection, `offline` as last will | QoS 1, retained. Keepalive 15 s |

A one-element queue lets fresh observations replace older ones. A low-priority worker handles the network. The device skips disconnected samples and has no history replay. Brief states and even entire short runs can be missed. The broker can retain an obsolete `online` value. Mark data stale after five seconds without a fresh state, show the time of the last reading and mark the device offline on its will. A disconnect gives no information about whether the shaft is moving.

Example during a run, formatted for reading.

```json
{
  "v": 1, "device": "agitator-01", "boot": "0123456789abcdef", "seq": 2,
  "ts_ms": 1700000002000, "uptime_ms": 2000, "run": 1,
  "state": "playing", "rpm_tenths": -219, "duration_s": 410,
  "interval_elapsed_ms": 1000, "active_ms": 1000, "temp_c": 23.1,
  "pulses": 1168, "presets": 10, "oled_ok": true, "nvs_ok": true
}
```

| Field | Interpretation |
|---|---|
| `v`, `device` | Integer schema version 1 and device ID. Reject a mismatch with the topic and quarantine unknown versions. Ignore extra fields in v1. |
| `boot`, `seq` | Random ID per boot, exactly 16 lowercase hex characters. Sequence starts at 1 per boot and counts publication attempts. Deduplicate by (device, boot, seq). A contiguous sequence can still have time gaps. |
| `ts_ms`, `uptime_ms` | Sample time in Unix UTC milliseconds after SNTP sync and monotonic milliseconds since boot. Also store server receipt time. Use uptime for within-boot elapsed time and flag clock jumps. |
| `run` | Boot-local number. Zero before first start. Increments on stopped → playing, stays unchanged through pause, resume and stop. Key runs by (device, boot, run) for nonzero runs. |
| `state` | `stopped`, `playing`, `slowing` or `paused`. During `slowing` pulses can continue until a pending pause or stop completes. Stopped samples retain the last run number while a user edits the next settings. |
| `rpm_tenths` | Signed setpoint −1500…1500. Divide by 10 for RPM. The setting persists at pause and stop. At zero during PLAY the timer continues and steps cease. There is no shaft sensor. |
| `duration_s` | Configured seconds 0…359999. Zero means continuous. Time edits take effect on confirmation. |
| `interval_elapsed_ms`, `active_ms` | Timed interval progress and total PLAY time. Both freeze on pause and clear on stop or expiry. An accepted interval change resets interval progress. Continuous mode keeps it zero. Active time includes PLAY at zero RPM. |
| `temp_c` | Celsius to tenths, −55…125, or JSON `null` for unavailable or stale. No thermal shutdown. |
| `pulses` | Software STEP command count since boot, unsigned 32-bit with wrap. Counts both directions. No confirmation of motion or motor power. |
| `presets`, `oled_ok`, `nvs_ok` | Occupied slots 0…10, recent successful display transfer and availability of settings storage. These booleans cannot verify visibility or the last save. |

## Test without a board

Use the project's [ESP-IDF Python environment](firmware.md#toolchain), clang++, OpenSSL 3, Mosquitto and its CLI clients. The test binds only to loopback on a temporary port, uses disposable keys and stops the broker on exit.

```bash
export IDF_COMPONENT_MANAGER=1
source ../esp/v5.4/esp-idf/export.sh
python -m unittest discover -s tests
python tests/mqtt_local.py
```

The [test](../tests/mqtt_local.py) compiles [firmware JSON encoding](../main/telemetry.hpp), compares five samples with the fixture, generates a temporary NVS image and sends samples with a CLI publisher. It checks access restrictions and the retained will. The USB provisioning tests simulate the serial transport. Neither test establishes a Wi-Fi connection from the ESP32.

## Dedicated broker prerequisites

Use a private lab network. Provide 2.4 GHz WPA2-Personal Wi-Fi, DHCP, DNS and reachable NTP (UDP 123). The broker must have a stable DNS name in its certificate's subject alternative names. The device waits for time sync before certificate validation. Unless `--ntp` is set, the broker host must also serve NTP.

Use a separate lab CA, a server certificate, a unique client certificate for each device and a separate read identity for the collector. Keep the CA signing key offline. This example follows the loopback test. Substitute real paths and bind only on the private interface. Restrict the port to lab clients. Check the [Mosquitto configuration reference](https://mosquitto.org/man/mosquitto-conf-5.html) for the chosen version.

```conf
listener 8883 <private-lab-address>
allow_anonymous false
cafile /etc/mosquitto/tls/ca.pem
certfile /etc/mosquitto/tls/broker.pem
keyfile /etc/mosquitto/tls/broker.key
require_certificate true
use_identity_as_username true
acl_file /etc/mosquitto/lab.acl
```

Example `lab.acl` for client certificate Common Names `agitator-01` and `lab-core`.

```text
user agitator-01
topic write lab/v1/agitator/agitator-01/state
topic write lab/v1/agitator/agitator-01/availability
user lab-core
topic read lab/v1/agitator/agitator-01/#
```

Use a dedicated listener without any anonymous or plaintext fallback. Grant each additional publisher its own two exact topics. Keep device, collector, Frigate and browser credentials separate. The browser accesses the lab application over HTTPS.

## Provision once the lab is ready

1. Confirm the [current partition table](../partitions.csv) is flashed. Close any monitor, stop the motor, disconnect VMOT and use the SuperMini's native USB. Verify the target port each time. Provisioning resets the controller.
2. Keep the three PEM files outside this repository. Use a directly lab-CA-signed client certificate with client authentication usage and a matching unencrypted P-256 private key. Each file must fit in 3999 bytes. The device never needs the CA signing key.
3. In the IDF shell, replace these example hosts and paths. Omit `--port` for a dry run. The tool prompts for SSID (1–32 bytes) and masks the passphrase (8–63 bytes). Keep secrets out of command history and chat.

```bash
KEYS="$HOME/.config/lab/agitator-01"
python tools/provision.py --device agitator-01 \
  --broker mqtt.lab.home.arpa --ntp time.lab.home.arpa \
  --ca "$KEYS/ca.pem" --cert "$KEYS/agitator-01.pem" --key "$KEYS/agitator-01.key"
```

4. Repeat with `--port /dev/cu.usbmodem1101` appended, using the actual port. MQTT defaults to 8883, overridden by `--mqtt-port`. The [tool](../tools/provision.py) validates identity, generates a private temporary [NVS image](https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32c3/api-reference/storage/nvs_partition_gen.html), checks the board's partition table, writes and verifies only `labnet`, then reboots. Wi-Fi and client keys are **plaintext in device flash**. Read-only limits firmware writes. Protect physical access and revoke the client certificate if a board is lost.
5. Check `./tools/device.sh idle`, then `./tools/device.sh monitor`. Expect `mqtt=online` after association, time sync and broker connection. Check actual delivery from the lab host with the collector's own credentials.

```bash
mosquitto_sub -h mqtt.lab.home.arpa -p 8883 \
  --cafile ca.pem --cert lab-core.pem --key lab-core.key \
  -t 'lab/v1/agitator/agitator-01/#' -v
```

| USB value after `mqtt=` | If it persists |
|---|---|
| `unconfigured` | Blank network partition. Local operation only. |
| `fault` | Check boot logs, partition layout, provisioning and allocation errors. |
| `wifi` | Check SSID, signal, WPA2, passphrase and DHCP. |
| `clock` | Check NTP host, DNS and UDP 123. |
| `broker` | Check broker DNS, firewall, server name, CA, certificate dates and client authentication. |
| `online` | MQTT connected. Verify messages at the subscriber to catch ACL and routing mistakes. |

With VMOT off, run a short local timed trial. Check pause, resume, zero speed and expiry against the OLED. Interrupt the lab network during a second trial. Confirm that controls, encoder, display and countdown remain responsive, the dashboard shows stale data and reconnect produces current observations without catch-up. Check pulse timing under radio load before relying on powered motion. The network task uses [ESP-MQTT](https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32c3/api-reference/protocols/mqtt.html) and disables Wi-Fi power saving.

To rotate credentials, repeat provisioning. To remove network settings with VMOT off, run `python tools/provision.py --clear --port /dev/cu.usbmodem1101` on the verified port. This erases the 32 KiB network partition only. Revoke retired identities at the broker too.
