# Agitator 01 • remote panel

Open [the control panel](https://frigate.polzaoil.ru:5443/agitator/) on a phone or laptop. Pair each browser once with a fresh six-digit code from the OLED. The panel needs internet access for both methods. Use Bluetooth for first setup. Once the device is online, browsers can [pair from anywhere](#pair-online) with help from someone at the board.

**Pairing gives full remote control, including starting the motor.** Only share a code with someone you trust to operate the agitator. There is no guard sensor, motor power feedback or shaft encoder. The panel reports commanded speed. A4988 EN is grounded, so a stopped motor may still have winding current. Keep the rotating area guarded and use a local power cutoff. Only test with VMOT off during setup.

## Pair an Android phone

The SuperMini tries the last verified Wi-Fi network immediately. Bluetooth advertises for the first five minutes of **every** boot in parallel with Wi-Fi. Opening setup leaves the current network connected until you submit a change.

1. With VMOT off, turn on USB power or tap RST once. Keep the controller STOPPED on the main screen outside the editors. Enable Bluetooth and allow nearby device access for Chrome.
2. Open [the panel](https://frigate.polzaoil.ru:5443/agitator/) in **Chrome on Android**. Use mobile data if necessary. Refresh an old access-key screen.
3. Tap **Pair with Bluetooth** and select **Agitator 01**. Read the six digits on the OLED and type them on the phone, including any leading zeroes. Tap **Pair this browser**. You have two minutes or until the five-minute Bluetooth window closes, whichever comes first. If a digit was wrong, start again with a fresh code.
4. When offline, the panel opens **Set up Wi-Fi** automatically. Enter the exact network name and password for a 2.4 GHz WPA2-Personal network. The SSID takes 1–32 UTF-8 bytes and the password takes 8–63. Tap **Connect to Wi-Fi**. Keep the device stopped and the tab open. If already paired, choose **Set up Wi-Fi → Find Agitator 01**. To reopen an expired window, stop the device, switch VMOT off and tap RST.
5. The board tests the network in RAM for up to 20 seconds. It saves the new profile only after getting an IP address on that network, then starts the server connection. On failure it returns to the previous profile. Wait for two arcs over the dot on the OLED and check that the browser shows the current speed and time.

## Pair online

1. On a new phone or laptop open [the same panel](https://frigate.polzaoil.ru:5443/agitator/) and select **Pair online**. This option is available when the server has fresh telemetry. The browser can be on a different network and needs no Bluetooth.
2. At the stopped controller, highlight **PRESETS** on the main screen. From RPM turn one click counterclockwise. **Hold** the knob for two seconds and release. A short click would open the preset menu.
3. Read the six digits from the OLED or ask someone there to read them to you privately. Enter them in the browser within two minutes. Click the knob to cancel. A press of Start/Stop during pairing only dismisses the screen. A successful claim or three wrong online guesses consume the code. Each new browser needs a new code.

The [OLED indicator](controls.md#connection-indicator) shows × when Wi-Fi is down, one arc over a dot when Wi-Fi has an IP address, and two arcs when MQTT connects. USB reports `mqtt=pair` with no saved network, `joining` while testing a change, `wifi` during reconnect, `clock` during time sync, `broker` during the secure handshake and `online` on connection. The network needs DHCP, DNS, NTP to `pool.ntp.org` on UDP 123 and outbound TLS to `frigate.polzaoil.ru` on TCP 5443. Local operation and saved Wi-Fi retries continue after Bluetooth closes.

## Manage access

Use **Browsers** to see paired devices and when they joined. **Remove** revokes another browser. **Sign out** revokes this one. Both leave motion unchanged. A lost phone can be removed from another paired browser. Every paired browser has the same rights. A secure, HttpOnly, SameSite=Strict cookie scoped to `/agitator/` lasts 180 days in that browser profile. Clearing cookies, using a new browser or leaving private browsing requires a fresh pairing. There is no admin password or operator key to type.

## Operation

- **Start** applies the displayed signed speed and duration and requires confirmation. RPM runs from −99.9 to +99.9. Starting and resuming require a nonzero speed. Time is HH:MM:SS up to 99:59:59. Zero duration is continuous.
- **Pause** freezes the run. **Resume** uses the actual device setting. **Stop & reset** stops pulses and restores the full interval. A local press, timeout, watchdog or loss of the OLED still takes precedence.
- **Apply settings** changes the current values, including while running. Speed zero leaves the timer advancing in PLAY. Changing duration restarts interval progress. **Reset edits** restores the latest device values in the form.
- **Load** stops any current run and restores the chosen slot. **Save current** stores the device settings in P1–P10, replacing that slot. Apply edited values first.
- Check for controller confirmation. A timeout is indeterminate. Inspect the panel before retrying. While the local operator is editing or using a menu, finish that action before sending a new configuration or start.
- **If contact is lost, the ESP32 continues independently.** A timed run stops at expiry. Continuous mode can continue indefinitely. Offline controls are locked and any displayed values are historical. Reconnection never starts a run by itself.

For a first supervised check with VMOT off, compare the OLED with the web panel. Set +0.3 RPM and 00:00:10. Start, pause, wait three seconds and resume. Confirm automatic stop, restore your original settings, then check USB. The idle test expects zero pulses since boot, so run it before this test.

## Server and device profiles

The deployed service is a standalone Go container named `lab-agitator` on `vidsrv`. It keeps only the last observation in RAM. The existing Nginx TLS listener proxies `/agitator/` to loopback 18440 and the exact `/agitator/mqtt` WebSocket path to loopback 18441. Neither listener binds to a public interface. No new forwarded ports, Frigate database access or Frigate API credentials are required. The ESP32 validates the server certificate with the ESP-IDF root bundle and authenticates over WSS. The server holds a device credential verifier and a separate, device-specific pairing secret. Nginx forwards only the two agitator cookies to the web service. POST requests require a custom header, JSON and the [Go cross-origin check](https://pkg.go.dev/net/http#CrossOriginProtection). The anonymous landing page exposes connectivity, never measurements. Other apps served under the same HTTPS origin must be trusted. A URL path alone provides no same-origin isolation.

The app persists keyed session digests and browser metadata in `/opt/lab-agitator/data/sessions.json`. Codes, pending requests and telemetry are volatile. Online codes come only from the authenticated board over the non-retained `pair` MQTT topic. The service clears them on disconnect, cancellation, timeout or use. A matching `paired` message on the command channel dismisses the display. Pairing never issues a motor operation.

For [Web Bluetooth](https://developer.chrome.com/docs/capabilities/bluetooth), the browser forwards a one-time server challenge to the controller. After the user enters the OLED digits, the browser relays a device proof bound to those digits and challenge. The server checks the proof with [HMAC-SHA256](https://pkg.go.dev/crypto/hmac) and consumes the challenge. For Wi-Fi setup, a paired browser exchanges a fresh device challenge for an attempt-specific encryption key. The browser uses [AES-GCM](https://developer.mozilla.org/en-US/docs/Web/API/AesGcmParams) with a random IV and sends encrypted fragments directly to the board. The network name and password stay out of HTTP requests.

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

The Mac keeps `operator.txt` as an offline seed for compatibility with the original USB profile. The provisioning tool derives `pairing.hex` from it. Only `pairing.hex` and `device.sha256` go into the private server configuration. Protect the seed, derived key and MQTT device key. If the seed or derived key is compromised, replace the seed, regenerate the profile, update the board by USB and redeploy. This invalidates previous browser cookies. Rotate `device.txt` too if the device credential was compromised. To take the panel offline, stop the `lab-agitator` container on vidsrv. Remove only the marked block from `/opt/nginx/nginx.conf` in place, test with `docker exec nginx nginx -t` and reload with `docker exec nginx nginx -s reload`. A server shutdown leaves motion running under local control.

## Local verification

```bash
clang++ -std=c++17 -Wall -Wextra -Werror -Imain tests/remote.cpp -o /tmp/check-remote
/tmp/check-remote
clang++ -std=c++17 -Wall -Wextra -Werror -Imain tests/pairing.cpp -o /tmp/check-pairing
/tmp/check-pairing
clang++ -std=c++17 -Wall -Wextra -Werror -Imain tests/pair_code.cpp -o /tmp/check-code
/tmp/check-code
(cd remote && go test ./... && go vet ./... && go build -o /tmp/agitator-panel .)
work=$(mktemp -d)
npm install --prefix "$work" mqtt@5.18.1 playwright-core@1.66.1
"$work/node_modules/.bin/playwright-core" install chromium-headless-shell
NODE_PATH="$work/node_modules" node tests/panel.cjs /tmp/agitator-panel
```

The browser test starts a local process with disposable keys and a simulated MQTT device. It pairs two browsers independently, reloads and revokes a session, exercises encrypted Wi-Fi setup with a mock Bluetooth transport, checks that the Wi-Fi fields stay out of HTTP requests, and verifies all seven remote actions, acknowledgements, phone layout and offline lock. Use free loopback ports 18440 and 18441. Never point a simulator at a commissioned controller's broker.
