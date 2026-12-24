# Agitator 01 • MQTT control link

This is the deployed WebSocket profile. The [private mTLS profile](mqtt.md) is a separate, publish-only option. Read [operator controls and pairing](remote.md) before commissioning a replacement board.

## Network and identity

```text
Paired browser ── HTTPS /agitator/api/ ──▶ Nginx ──▶ 127.0.0.1:18440
                                                    Go panel + broker
ESP32 ◀──── MQTT over WSS /agitator/mqtt ── Nginx ◀──▶ 127.0.0.1:18441
Paired phone ◀──────── encrypted BLE ────────▶ ESP32
```

The board opens `wss://frigate.polzaoil.ru:5443/agitator/mqtt` with the `mqtt` WebSocket subprotocol. It uses a clean MQTT session, client ID and username `agitator-01`, a device-specific credential and the ESP-IDF root bundle. The server verifies the credential against a stored digest. Nginx rejects a browser Origin on the MQTT path. Browsers read the HTTPS API once per second and can use an authorized direct Bluetooth connection instead. The [Nginx routes](../remote/routes.conf), [Go service](../remote/main.go) and [ESP32 network task](../main/telemetry.cpp) implement these paths.

**Only power one board with the Agitator 01 profile at a time.** Two boards sharing an MQTT client ID can displace each other. A second independent agitator needs its own identity, credentials, topics and server support. The current broker serves one device. Use the [loopback test](remote.md#local-verification) for development. Keep the hardware credentials, Wi-Fi details, pairing cookies and generated NVS files outside Git.

## Topics

All names start with `lab/v1/agitator/agitator-01/`. The board publishes the first three topics and subscribes only to the last.

| Suffix | Sender | Delivery | Payload |
|---|---|---|---|
| `state` | ESP32 | QoS 0, unretained | JSON state about once per second, also after commands and on run transitions |
| `availability` | ESP32 or last will | QoS 1, retained | `online` on connection, `offline` as last will |
| `pair` | ESP32 | QoS 0, unretained | Temporary OLED code or cancellation, described below |
| `command` | Service | QoS 0, unretained | Control request, pairing handshake or receipt |

The ESP32 replaces old queued observations with the latest snapshot. It skips disconnected observations. The panel retains the most recent state in memory. There is no replay or run archive. A retained availability value by itself never enables a control.

## State

The [v1 base fields](mqtt.md#wire-contract) are shared with the telemetry profile. This illustrative WSS sample uses a synthetic boot ID and timestamp.

```json
{
  "v": 1, "device": "agitator-01", "boot": "0123456789abcdef",
  "seq": 25, "ts_ms": 1700000025000, "uptime_ms": 42000,
  "run": 0, "state": "stopped", "rpm_tenths": 3, "duration_s": 10,
  "interval_elapsed_ms": 0, "active_ms": 0, "temp_c": null,
  "pulses": 0, "presets": 1, "oled_ok": true, "nvs_ok": true,
  "hb": 1, "rssi": -53, "wifi_reason": 0, "reset": 1, "wifi_drops": 0,
  "mqtt_connections": 1, "publish_errors": 0, "confirmed": 24,
  "drive_tenths": 0, "reveal": true, "revision": 4, "ack": 0, "result": "none",
  "slots": [[3,10], null, null, null, null, null, null, null, null, null]
}
```

| Extension | Meaning |
|---|---|
| `hb`, `confirmed` | Version 1 requests a receipt. Confirmed is the highest state sequence with a valid return receipt before this sample. It is not a count of received packets. |
| `rssi`, `wifi_drops`, `wifi_reason` | Latest station signal in dBm, sampled about every five seconds, disconnect events since boot and last numeric reason. RSSI zero means unavailable. A deliberate network change can add a disconnect. |
| `reset` | Numeric [ESP-IDF reset reason](https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32c6/api-reference/system/misc_system_api.html). Check the boot log alongside this value. |
| `mqtt_connections`, `publish_errors` | Successful MQTT connections and local state publish failures since boot. A successful QoS 0 write does not prove delivery. |
| `drive_tenths` | Current signed speed command after ramp limiting, in tenths of RPM. The configured target stays in `rpm_tenths`. Neither is a shaft measurement. BLE appends this value after the ten-slot array. |
| `revision` | Shared local, BLE and MQTT control revision. Editing the physical controls can change it. |
| `ack`, `result` | Last processed MQTT command sequence and outcome. Values include `none`, `ok`, `stale`, `panel`, `invalid` and `storage`. BLE has an independent acknowledgement. |
| `reveal`, `slots` | Automatic online code support and ten P1–P10 entries. Each entry is null or a pair of signed speed in tenths of RPM and duration in seconds. |

## Bluetooth network status

The [encrypted BLE snapshot](../main/direct.hpp) ends in `…, slots, drive_tenths, network]`. The optional final string uses the same [connection state](../main/pair_code.hpp) as the OLED. The MQTT JSON format is unchanged.

| Value | Board status |
|---|---|
| `online` | On the WSS profile the board has a recent return receipt. |
| `wifi` | The station has an IP address and is waiting for time sync, the broker or a fresh receipt. |
| `offline` | No usable Wi-Fi path, including during setup or reconnection. |
| `unknown` | The firmware cannot report network state. |

Older panels ignore the trailing value. With older firmware the panel uses the paired session's `online` flag while on BLE. A missing or negative server result leaves the Wi-Fi status unknown. The panel only marks a control route active after a fresh reading with a working OLED and a valid control revision. See [connection indicators](remote.md#connection-indicators).

## Heartbeat and freshness

1. The service validates the state, boot ID and increasing sequence. Both the receipt age and the absolute difference from device UTC must be under four seconds. Stale data locks controls. A healthy link with `oled_ok=false` shows **Нет экрана** and keeps motion locked.
2. For each fresh `hb=1` observation the service replies on `command` with `seen <boot> <seq> <uptime_ms>`. Example for the sample above is `seen 0123456789abcdef 25 42000`. This message does not enter the motor queue or change the control revision.
3. The [receipt validator](../main/heartbeat.hpp) checks the boot, increasing sequence within the current connection and age against the ESP32's monotonic clock. Two OLED arcs require a confirmed sample less than four seconds old. If no fresh receipt returns for 12 seconds, the network worker asks ESP-MQTT to disconnect and reconnect. The local timer continues independently.
4. MQTT also negotiates a 15-second keepalive. The [ESP-MQTT client](https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32c3/api-reference/protocols/mqtt.html) checks at half that interval. The [deployed broker implementation](https://github.com/mochi-mqtt/server/blob/v2.7.9/clients.go#L261-L268) uses a 22-second socket deadline for this setting. TCP connectivity can outlast useful telemetry. A broker connection alone used to light both arcs on firmware `8c8d57b`.

Deploy the receipt-capable server **before** the new firmware. Old firmware omits `hb` and continues to work with this server. The private telemetry profile has no subscriptions and uses no return heartbeat.

## Motor command contract

An authenticated browser supplies the observed boot and revision to the service. Only a fresh, OLED-ready snapshot permits a request. The service adds the observed sequence and monotonic sample time and publishes one ASCII line without a trailing newline.

```text
<boot> <seq> <revision> <uptime_ms> <action> <rpm_tenths> <duration_s> <slot>
```

| Action | Behavior |
|---|---|
| `set` | Update speed and duration without starting a stopped device. A duration change resets interval progress. Zero RPM in PLAY keeps time advancing. |
| `start` | Apply values and start from stopped at nonzero speed. |
| `pause`, `resume` | Freeze or resume a run. Resume needs nonzero speed. |
| `stop` | Ramp STEP frequency down and restore the configured duration. EN remains grounded. |
| `save`, `load` | Use slot 1–10. Save the current device settings or stop and restore an occupied slot. |

During a normal stop or pause, `state=slowing` (BLE index 3) is followed by `stopped` or `paused` only after the ramp reaches zero. The controller accepts only stop while slowing. A command acknowledgement reports acceptance, not completion of braking. At 150 RPM allow about 7.5 seconds. A timed run starts braking before expiry. A zero setpoint keeps `state=playing` and the run clock advancing.

Speed is −1500 through 1500 tenths of RPM. Duration is 0 through 359999 seconds. Zero duration is continuous. Non-preset operations use slot zero. See the [bounded decoder and state transitions](../main/remote.hpp). The ESP32 rejects mismatched boots, non-increasing command sequences, future samples and samples older than 4500 ms. Stop can supersede an earlier command and bypass the local revision check. The HTTP service still checks the current snapshot before sending. HTTP 202 signals publication only. Check `ack` and `result` in the subsequent observation. A missing acknowledgement means the outcome is uncertain. No command is automatically retried.

**A network failure does not stop a run.** Timed motion follows the local interval. Continuous operation can persist until a local stop or fault. A measured shaft speed, guard sensor and power cutoff are outside this protocol.

## Pairing messages

An unpaired browser can request a display code with `POST /api/reveal`. Only the server constructs the fixed `reveal 0 0 0` action with a current boot, sequence, revision and uptime. The board requires an idle main screen and a stopped controller. The pair topic returns `<request-seq> <three-digits>` or `<request-seq> can` for cancellation. A manually revealed code omits the sequence. The service binds automatic requests to the browser's HttpOnly claim cookie, allows one guess and sends `paired <three-digits>` to dismiss the OLED after an attempt. Never log the payloads. See [pairing limits and recovery](remote.md#pair-online). Remote requests only display codes. They grant no control until successful verification.

## Investigate a dropout

Open the Wi-Fi details in the Russian panel when using the server. Compare USB, the panel timestamp and the broker log at the same instant. USB is local time since boot. Server logs use UTC. On the host, `docker logs --since 15m lab-agitator` shows transitions, timeouts and sequence gaps. The application does not log the pairing digits. Check that the host clock is synchronized.

| Evidence | Interpretation and next check |
|---|---|
| `mqtt=pair`, `wifi`, `clock`, `broker` | No saved network, waiting for DHCP, time synchronization, or WSS login respectively. Check the [network requirements](remote.md#pair-online). |
| `mqtt=stale` with one arc | MQTT is up but the last confirmed sample is old or absent. Compare `sent` and `confirmed`, server timestamps and broker timeouts. |
| `mqtt=online` with two arcs | The WSS service returned a recent receipt. Check **Сервер** versus **Bluetooth** on the phone and whether the OLED is ready. |
| `connection=stale`, `disconnected`, `clock` or `waiting` in authenticated state | A late sample, closed MQTT transport, inconsistent UTC time or no sample since service start. The panel distinguishes these from an HTTP failure. |
| Uptime restarts and boot ID changes | Investigate reset logs and the 3.3 V rail. Check startup with motor power off. |
| Same boot, Wi-Fi disconnects increase | Check RSSI, antenna selection and [disconnect reason codes](https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32c6/api-guides/wifi.html). |
| Same boot and stable association, MQTT reconnects increase | Check DNS, TLS reachability, the network path and broker logs. RSSI alone cannot isolate the cause. |
| A gap coincides with network discovery | Earlier firmware waited for the radio scan. Current firmware starts an asynchronous scan and services MQTT while it runs. A deliberate network change still disconnects Wi-Fi. |
