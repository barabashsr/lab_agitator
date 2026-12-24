# Agitator 01 • remote panel

Open [the operator panel](https://frigate.polzaoil.ru:5443/agitator/) on a phone or desktop. The operator key is in `~/.config/lab/agitator-01/operator.txt` on the provisioning Mac. Copy the full line into the access field. Keep it in a password manager. The **Lock** button or a reload clears the app's in-memory key. Locking a browser does not stop a run. Keep the device key private and separate.

**Anyone with the operator key can start motion from anywhere.** No local arming is required. There is no guard sensor, motor power feedback or shaft encoder. The panel reports commanded speed. A4988 EN is grounded, so a stopped motor may still have winding current. Keep the rotating area guarded and use a local power cutoff. Only test with VMOT off during setup.

## Pair an Android phone

The SuperMini tries the last verified Wi-Fi network immediately. Bluetooth advertises for the first five minutes of **every** boot in parallel with Wi-Fi. Opening Bluetooth setup leaves the current network connected until you submit a change. The original Espressif app and OLED code are retired.

1. With VMOT off, turn on USB power or tap RST once. Leave the encoder and BOOT alone. Allow nearby device access for Chrome and enable Bluetooth on the phone.
2. Open [the same panel](https://frigate.polzaoil.ru:5443/agitator/) in **Chrome on Android**. Use mobile data if the phone is away from a working network. Unlock with the usual operator key. **Set up Wi-Fi** works while the instrument is offline.
3. Tap **Set up Wi-Fi → Find Agitator 01** and select **Agitator 01** in the browser picker. The browser asks for permission. There is no Bluetooth PIN.
4. Type the exact network name and password for a 2.4 GHz WPA2-Personal network. The SSID takes 1–32 UTF-8 bytes and the password takes 8–63. Tap **Connect to Wi-Fi**. Keep the device stopped and the tab open. If the window has expired, stop the board and tap RST once to reopen it.
5. The board tests the network in RAM for up to 20 seconds. It saves the new profile only after getting an IP address on that network, then starts the server connection. On failure it returns to the previous profile. A Wi-Fi success confirms local network access. The panel becomes live once MQTT also connects.

USB reports `mqtt=pair` when there is no saved network, `joining` while testing a change, `wifi` during reconnect, `clock` during time sync, `broker` during the secure handshake and `online` on connection. The network needs DHCP, DNS, NTP to `pool.ntp.org` on UDP 123 and outbound TLS to `frigate.polzaoil.ru` on TCP 5443. BLE advertising stops at five minutes even if Wi-Fi is down. Local operation and saved Wi-Fi retries continue.

The connection uses [Web Bluetooth](https://developer.chrome.com/docs/capabilities/bluetooth) from the HTTPS panel. The page derives a setup-only key from the signed-in operator key with [HKDF](https://developer.mozilla.org/en-US/docs/Web/API/SubtleCrypto/deriveKey). The USB profile contains the same derived key. Each submission uses [AES-GCM](https://developer.mozilla.org/en-US/docs/Web/API/AesGcmParams) with a new random IV and a per-attempt device challenge. Only encrypted fragments cross BLE. No Wi-Fi credentials are submitted to the server. Keep the operator key private. Browser Bluetooth support varies, so use Chrome on Android for setup.

## Operation

- **Start** applies the displayed signed speed and duration and requires confirmation. RPM runs from −99.9 to +99.9. Starting and resuming require a nonzero speed. Time is HH:MM:SS up to 99:59:59. Zero duration is continuous.
- **Pause** freezes the run. **Resume** uses the actual device setting. **Stop & reset** stops pulses and restores the full interval. A local press, timeout, watchdog or loss of the OLED still takes precedence.
- **Apply settings** changes the current values, including while running. Speed zero leaves the timer advancing in PLAY. Changing duration restarts interval progress. **Reset edits** restores the latest device values in the form.
- **Load** stops any current run and restores the chosen slot. **Save current** stores the device settings in P1–P10, replacing that slot. Apply edited values first.
- Check for controller confirmation. A timeout is indeterminate. Inspect the panel before retrying. While the local operator is editing or using a menu, finish that action before sending a new configuration or start.
- **If contact is lost, the ESP32 continues independently.** A timed run stops at expiry. Continuous mode can continue indefinitely. Offline controls are locked and any displayed values are historical. Reconnection never starts a run by itself.

For a first supervised check with VMOT off, compare the OLED with the web panel. Set +0.3 RPM and 00:00:10. Start, pause, wait three seconds and resume. Confirm automatic stop, restore your original settings, then check USB. The idle test expects zero pulses since boot, so run it before this test.

## Server and device profiles

The deployed service is a standalone Go container named `lab-agitator` on `vidsrv`. It keeps only the last observation in RAM. The existing Nginx TLS listener proxies `/agitator/` to loopback 18440 and the exact `/agitator/mqtt` WebSocket path to loopback 18441. Neither listener binds to a public interface. No new forwarded ports, Frigate database access or Frigate API credentials are required. The server holds SHA-256 verification hashes of two independent random 256-bit keys. Requests use the operator bearer key over HTTPS. The device validates the server certificate with the ESP-IDF root bundle and authenticates with its own MQTT username and key over WSS.

The [private mTLS profile](mqtt.md) remains available for a future lab installation. It only publishes observations. The USB-installed remote profile replaces that profile and subscribes only to `lab/v1/agitator/agitator-01/command`. It adds `revision`, `ack`, `result` and `slots` to v1 state. Each slot contains null or a pair of signed tenths of RPM and duration seconds. The browser never connects directly to MQTT.

Commands use QoS 0 with no retention or retries. The server requires fresh device state and an authenticated request matching the current boot and revision. It sends a space-separated boot ID, observed sequence, revision, observed uptime, action, speed, duration and slot. The controller checks the boot, increasing sequence and a 4500 ms monotonic lifetime. Panel activity invalidates previous revisions except for stop. A following state acknowledges the request sequence and result. The application cannot guarantee delivery or serve as an emergency stop.

## Reproduce the installation

Run from the agitator repository. Use a fresh [ESP-IDF build](firmware.md#toolchain) with Bluetooth enabled. The installation here uses `build-onboard/`. Flash all three regions on a first install. For an already commissioned device keep the original keys.

```bash
export IDF_COMPONENT_MANAGER=1
source ../esp/v5.4/esp-idf/export.sh
idf.py -B build-onboard -G 'Unix Makefiles' -DSDKCONFIG="$PWD/build-onboard/sdkconfig" -DAGITATOR_DEVKIT=OFF reconfigure build
python tools/remote_profile.py
```

The last command creates missing keys under `~/.config/lab/agitator-01/` with owner-only permissions and prepares a temporary profile. Back them up securely. When replacing the board or changing its key, verify the USB port, close the monitor and disconnect motor power. Run `python tools/remote_profile.py --port /dev/cu.usbmodem1101`. The tool checks the flash layout, writes only `labnet`, verifies it and reboots. Wi-Fi credentials live in the `agitator/station` NVS record and the remote device key and setup key in `labnet`. Flash storage is plaintext. The old `wifi_paired` flag permits fallback to an existing verified ESP-IDF station profile until a new one is saved. Clearing `labnet` via [the USB tool](mqtt.md#provision-once-the-lab-is-ready) disables network operation but leaves station settings and presets on flash.

Build on an ARM64 Mac with Go 1.25 or newer, Docker and Ansible. The playbook uses the existing inventory for connection details and checks the target host. It touches only this app and a marked block in the existing Nginx configuration. Nginx configuration validation precedes a graceful reload. The pre-install backup is `/opt/lab-agitator/nginx.before`. If a separate server deployment regenerates Nginx, reapply this playbook.

```bash
./remote/package.sh
ansible-playbook -i ../security_bot/video-server/ansible/inventory/hosts.yml remote/deploy.yml
```

To rotate a compromised operator key, move only `operator.txt` to secure storage, rerun `python tools/remote_profile.py` and redeploy. After changing either key, update the USB profile as well. A previous operator key can still authorize Bluetooth until the setup key is replaced on the board. To take the panel offline, stop the `lab-agitator` container on vidsrv. Remove only the marked block from `/opt/nginx/nginx.conf` in place, test with `docker exec nginx nginx -t` and reload with `docker exec nginx nginx -s reload`. A server shutdown leaves motion running under local control.

## Local verification

```bash
clang++ -std=c++17 -Wall -Wextra -Werror -Imain tests/remote.cpp -o /tmp/check-remote
/tmp/check-remote
clang++ -std=c++17 -Wall -Wextra -Werror -Imain tests/pairing.cpp -o /tmp/check-pairing
/tmp/check-pairing
(cd remote && go test ./... && go vet ./... && go build -o /tmp/agitator-panel .)
work=$(mktemp -d)
npm install --prefix "$work" mqtt@5.18.1 playwright-core@1.66.1
"$work/node_modules/.bin/playwright-core" install chromium-headless-shell
NODE_PATH="$work/node_modules" node tests/panel.cjs /tmp/agitator-panel
```

The browser test starts a local process with disposable keys and a simulated MQTT device. It exercises encrypted Wi-Fi setup with a mock Bluetooth transport, checks that the Wi-Fi fields stay out of HTTP requests, and verifies all seven remote actions, acknowledgements, phone layout and offline lock. Use free loopback ports 18440 and 18441. Never point a simulator at a commissioned controller's broker.
