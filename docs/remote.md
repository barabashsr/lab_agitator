# Agitator 01 • remote panel

Open [the Russian control panel](https://lab.polzaoil.ru:5443/agitator/) on a phone or laptop. Pair each browser once with a fresh three-digit code from the OLED. The phone needs internet access to load the page and authorize a new connection. The agitator can work without Wi-Fi using [direct Bluetooth control](#control-over-bluetooth).

**Every paired browser can start motion.** Give codes only to trusted operators. There is no guard sensor, motor power feedback or shaft encoder. The panel reports commanded speed. A4988 EN is grounded, so a stopped motor may still have winding current. Keep the rotating area guarded and use a local power cutoff. Only test with VMOT off during setup.

## Install on Android

1. In a normal Chrome tab, open [Мешалка on the dedicated lab address](https://lab.polzaoil.ru:5443/agitator/). Check that the host is **lab.polzaoil.ru**. Keep the port **5443**.
2. On the first visit, pair this browser on the new host using the OLED code. [Online pairing](#pair-online) works without changing Wi-Fi. Previously authorized sessions stay on the old host.
3. Tap **Установить «Мешалка»**, or use Chrome’s menu → **Добавить на главный экран** → **Установить**. Check the name **Мешалка 01**. No need to remove Frigate. [Chrome installation guide](https://support.google.com/chrome/answer/9658361?hl=en&co=GENIE.Platform%3DAndroid)

The [previous Frigate-hosted path](https://frigate.polzaoil.ru:5443/agitator/) stays available for existing operators. Its URL falls inside Frigate’s root scope, so Android could open Frigate instead of offering a second installation. The lab hostname gives the panel a separate [origin](https://web.dev/articles/building-multiple-pwas-on-the-same-domain), service worker, permissions and host-only session cookies. Its manifest ID, launch URL and scope use `/agitator/`. The worker shows a connection warning if the page cannot load and never stores or replays commands.

## Pair an Android phone

The controller tries the last verified Wi-Fi network immediately. When a saved network exists it gives the station up to 3.5 seconds to associate, then waits 250 ms before starting Bluetooth. Bluetooth remains available at all times, even after a failed Wi-Fi attempt. Only one phone can hold the Bluetooth connection at a time. Multiple paired browsers can use the online panel simultaneously.

1. With VMOT off and the agitator stopped on the main screen outside the editors, enable Bluetooth and allow nearby device access for Chrome.
2. Open [the panel](https://lab.polzaoil.ru:5443/agitator/) in **Chrome on Android**. Use mobile data if necessary. Refresh an older panel. If you already see the controls, your browser is paired.
3. Choose **Через Bluetooth** and select **Agitator 01**. Enter the three digits from the OLED on the phone, including any leading zeroes. Tap **Подключить браузер**. The code expires after two minutes or one guess. The controller limits Bluetooth pairing to three proof requests in ten minutes. Existing paired sessions are independent of this limit.

## Control over Bluetooth

On a paired phone, tap **Подключить** under **Bluetooth** and select **Agitator 01**. From the Wi-Fi setup dialog, choose **Управлять без Wi-Fi** to reuse its connection. Wait for the green dot and **Управление** under **Bluetooth**. All seven operations are available. The OLED Wi-Fi symbol can still show × while Bluetooth works.

The phone needs internet access to authorize each new Bluetooth link. Mobile data works even if the agitator has no Wi-Fi. Once authorized, readings and commands go directly over the encrypted local connection. The open tab can continue working without internet until Bluetooth disconnects. A page refresh, lost Bluetooth link or board restart requires another connection. **Отключить** under **Bluetooth** switches back to server readings. Commands never automatically retry over the other channel. A dropped connection does not stop motion.

### Connection indicators

The two icons describe this browser's connection to the agitator. Other browsers can control the same board through the server while one phone uses Bluetooth.

| Indicator | What it means |
|---|---|
| **Wi-Fi · Управление** | This browser sends commands through the server. The phone can be using mobile data. |
| **Bluetooth · Управление** | Commands go straight to the nearby controller. Wi-Fi can reconnect without changing this route. |
| **Bluetooth · Настройка** | Bluetooth is open for scanning or setup. Tap **Управлять без Wi-Fi** to switch control to Bluetooth. |
| **Wi-Fi · В сети** | The server link is also live while this browser uses Bluetooth. |
| **Wi-Fi · Без сервера** / **Нет Wi-Fi** | The board reports Wi-Fi with no confirmed server link, or no usable Wi-Fi connection, respectively. These readings require firmware with [BLE network status](mqtt-control.md#bluetooth-network-status). |
| **Нет данных** / **Нет связи** | The state is unknown, or the indicated route lacks fresh readings. A server outage alone cannot establish that the board lost Wi-Fi. |
| **Только данные** | Readings are arriving but the controller has locked commands. Check the OLED. |

## Choose a Wi-Fi network

The [XIAO ESP32-C6](https://wiki.seeedstudio.com/xiao_esp32c6_getting_started/) supports Wi-Fi 6 on **2.4 GHz only**. A dual-band router can use one network name for both bands as long as 2.4 GHz is enabled and accepts WPA2-Personal. A phone or router with a cellular 5G uplink can share it through a 2.4 GHz hotspot. The browser can reach the online controller over either Wi-Fi band or mobile data.

1. Stop the agitator. Choose **Настройка Wi-Fi → Найти Agitator 01**. After first Bluetooth pairing this dialog opens automatically if the board is offline.
2. The board scans in the background and lists up to twelve distinct protected 2.4 GHz networks. Select the desired name in **Сеть · 2,4 ГГц**. A less negative dBm value means a stronger signal. **Обновить список** scans again. **Другая или скрытая сеть…** accepts a manual name. The SSID takes 1–32 UTF-8 bytes.
3. Enter the password (8–63 bytes) for a WPA2-Personal network and tap **Подключить к Wi-Fi**. Keep the tab open. The board tests the network in RAM for up to 20 seconds and saves the new profile only after getting an IP address on that network. On failure it returns to the previous profile and leaves Bluetooth available.
4. Wait for two arcs over the dot on the OLED and check the readings in the browser. USB reports numeric Wi-Fi disconnect reasons and the count of scanned networks. It omits network names and passwords.

If the scan lists a network but joining times out, check the signal as measured by the board. On this bench a network at −91 dBm was visible but did not connect. As a diagnostic, try a nearby 2.4 GHz WPA2 hotspot and scan again. The controller must get an IP address before it saves a new network. If the screen shows one arc, check network time and the secure server route. If it shows ×, check the local Wi-Fi link first.

## Pair online

1. Leave the controller **STOPPED** on its main screen, outside any editor or menu. End a paused run before requesting a code.
2. On the new phone or laptop open [the panel](https://lab.polzaoil.ru:5443/agitator/) and tap **Через интернет**. The browser can be on another network. The device shows the three digits automatically. No Bluetooth or encoder action is needed.
3. Enter the digits in the requesting browser promptly. They are valid for just under two minutes and one guess. If the person pairing is remote, verify that they just requested the code before giving it to them privately. **Every paired browser can start motion and revoke other browsers.** A code appearing unexpectedly can be dismissed with an encoder click. A press of Start/Stop during pairing also dismisses the screen and consumes the press.

Only one automatic request is active at a time. An authenticated control operation can dismiss this screen. The panel limits automatic requests to three per ten minutes until a successful pairing. After three wrong automatic guesses, use local Bluetooth or the manual method to pair successfully. The limits are held in memory and reset on service restart.

For manual pairing, highlight **PRESETS** on the stopped controller without opening the menu. Hold the encoder for two seconds, then release. Enter this code in the online form. This method also works when the firmware predates automatic display.

The [OLED indicator](controls.md#connection-indicator) shows × when Wi-Fi is down, one arc over a dot when Wi-Fi has an IP address, and two arcs for a fresh [return heartbeat](mqtt-control.md#heartbeat-and-freshness). USB reports `mqtt=pair` with no saved network, `joining` while testing a change, `wifi` during reconnect, `clock` during time sync, `broker` during the secure handshake, `stale` while waiting for the server to confirm a fresh reading and `online` when confirmed. The network needs DHCP, DNS, NTP to `pool.ntp.org` on UDP 123 and outbound TLS to `frigate.polzaoil.ru` on TCP 5443.

## Manage access

Use **Доступ** to see paired devices and when they joined. **Отключить** revokes another browser. **Выйти** revokes this one. Both leave motion unchanged. A lost phone can be removed from another paired browser. Every paired browser has the same rights. A secure, HttpOnly, SameSite=Strict cookie scoped to `/agitator/` lasts 180 days in that browser profile. Clearing cookies, using a new browser or leaving private browsing requires a fresh pairing. There is no admin password or operator key to type.

An existing Bluetooth connection checks access every 20 seconds when the server is reachable. With older firmware the browser checks every three seconds to read the server's connection status too. If the phone is offline, revocation cannot reach it until connectivity returns or the link closes. To terminate a local connection immediately, stop the device, remove motor power and reset the board.

## Operation

On a server connection, tap **Wi-Fi · Связь** below the readouts to check signal, uptime, last reset, Wi-Fi disconnects, MQTT connection count, published and confirmed sequences and local publish errors. A missing OLED gives **Нет экрана** even with working telemetry. See the [dropout checklist](mqtt-control.md#investigate-a-dropout).

- **Пуск**, **Пауза**, **Продолжить** and **Стоп и сброс** send commands with one tap over either connection. **Пуск** starts with the speed and duration in the editor. Starting and resuming require a nonzero speed.
- The slider covers −150.0 to +150.0 RPM. Use **−** and **+** for 0.1 RPM steps, **Реверс** to change the sign or **Обнулить** for zero. The ± buttons zoom the slider to a 5 RPM window. **Вся шкала** restores the full range. **Точно · 0,1** zooms around the current value. Switching scales alone sends nothing. You can also type a value.
- Swipe each timer column vertically, tap a neighbouring number or type two digits. Hours wrap at 99, minutes and seconds at 59, independently. The shortcuts add one minute, five minutes or one hour, up to 99:59:59. **∞** sets 00:00:00 for continuous operation.
- **Edits take effect automatically**, including during a run. Release the slider or roller to send the final value. Confirm typing with Enter or leave the field. The speed field accepts a decimal comma or point. A 200 ms delay groups quick taps. Watch the top readouts for the device response. A stopped agitator stays stopped when you edit a setting.
- **Пауза** freezes the run. **Продолжить** uses the actual device setting. **Стоп и сброс** restores the full interval and starts a controlled stop. **Торможение** indicates that pulses are still slowing to zero. At 150 RPM allow about 7.5 seconds. **Привод** shows the ramped speed command. The speed editor retains the setpoint. A timed run starts braking before the deadline. A local press, timeout, watchdog or loss of the OLED still takes precedence.
- Speed zero leaves the timer advancing in PLAY. Changing duration restarts interval progress. The browser keeps only the latest finished edit while a previous update awaits acknowledgement. Stop cancels unsent changes. Lost contact, a failed command or a change of connection discards them too.
- **Загрузить** stops any current run and restores the chosen slot. **Сохранить** stores the device settings in P1–P10, replacing that slot. Wait for edited values to reach the controller first. Both operations still ask for confirmation.
- Check for controller confirmation. A timeout is indeterminate. Inspect the panel before retrying. While the local operator is editing or using a menu, finish that action before sending a new configuration or start.
- **If contact is lost, the ESP32 continues independently.** A timed run stops at expiry. Continuous mode can continue indefinitely. Without live readings, controls lock and any displayed values are historical. Reconnection never starts a run by itself.

For a first supervised check with VMOT off, compare the OLED with the web panel. Set +0.3 RPM and 00:00:10. Start, pause, wait three seconds and resume. Confirm automatic stop, restore your original settings, then check USB. The idle test expects zero pulses since boot, so run it before this test.

## Server and device profiles

The deployed service is a standalone Go container named `lab-agitator` on `vidsrv`. It keeps only the last observation in RAM. The router forwards TCP 5443 to the existing video server. [The lab virtual host](../remote/lab.conf) serves only the panel and HTTPS API, redirecting `/` to `/agitator/`. Frigate stays on its original host. [The original routes](../remote/routes.conf) keep all previously paired browsers working. Only the original host serves controller MQTT. The existing Nginx TLS listener proxies `/agitator/` to loopback 18440 and the exact `/agitator/mqtt` WebSocket path to loopback 18441. Neither listener binds to a public interface. No new forwarded ports, Frigate database access or Frigate API credentials are required. The ESP32 validates the server certificate with the ESP-IDF root bundle and authenticates over WSS. The server holds a device credential verifier and a separate, device-specific pairing secret. Nginx forwards only the two agitator cookies to the web service. POST requests require a custom header, JSON and the [Go cross-origin check](https://pkg.go.dev/net/http#CrossOriginProtection). The anonymous landing page exposes connectivity, never measurements. Other apps served under the same HTTPS origin must be trusted. A URL path alone provides no same-origin isolation.

The app persists keyed session digests and browser metadata in `/opt/lab-agitator/data/sessions.json`. Codes, pending requests and telemetry are volatile. Online codes come only from the authenticated board over the non-retained `pair` MQTT topic. The service clears them on disconnect, cancellation, timeout or use. A matching `paired` message on the command channel dismisses the display. Pairing never issues a motor operation.

For [Web Bluetooth](https://developer.chrome.com/docs/capabilities/bluetooth), the browser forwards a one-time server challenge to the controller. After the user enters the OLED digits, the browser relays a device proof bound to those digits and challenge. The server checks the proof with [HMAC-SHA256](https://pkg.go.dev/crypto/hmac) and consumes the challenge. For Wi-Fi setup, a paired browser exchanges a fresh device challenge for an attempt-specific encryption key. The browser uses [AES-GCM](https://developer.mozilla.org/en-US/docs/Web/API/AesGcmParams) with a random IV and sends encrypted fragments directly to the board. Network names, scan results and passwords stay out of HTTP requests.

The direct control characteristic uses a random connection challenge and a separate derived key. Each snapshot authenticates the browser request nonce. Commands and snapshots use distinct AES-GCM associated data. A local command carries the connection ID, sample sequence, revision and board uptime. The controller applies the same command checks as for MQTT, with separate acknowledgements and a shared revision. Neither path bypasses the display watchdog or local controls.

The [private mTLS profile](mqtt.md) remains available for a future lab installation. It only publishes observations. The USB-installed remote profile replaces that profile and subscribes only to `lab/v1/agitator/agitator-01/command`. The browser never connects directly to MQTT.

An unpaired browser can POST to `/api/reveal` with the same origin and header checks as pairing. The server sends only a fixed `reveal 0 0 0` request with the current boot, sequence, revision and uptime. The ESP32 accepts it only on the MQTT path when stopped, idle and outside menus. It replies on the pair topic with the request sequence and three digits. An HttpOnly claim cookie binds the request to its browser. The session endpoint reports readiness to that browser without ever returning digits. A manual code from the encoder still uses the original three-digit message.

The [WSS contract](mqtt-control.md) lists all topics, state extensions, pairing frames and the four-second freshness checks. Motor commands use QoS 0 with no retention or retries. The server requires fresh device state and an authenticated request matching the current boot and revision. It sends a space-separated boot ID, observed sequence, revision, observed uptime, action, speed, duration and slot. The controller checks the boot, increasing sequence and a 4500 ms monotonic lifetime. Panel activity invalidates previous revisions except for stop. A following state acknowledges the request sequence and result. The application cannot guarantee delivery or serve as an emergency stop.

## Reproduce the installation

For the XIAO, use the [C6 build and provisioning flags](firmware.md#xiao-esp32-c6) in place of the C3 defaults below. Use only one controller per identity. Run from the agitator repository. Use a fresh [ESP-IDF build](firmware.md#toolchain) with Bluetooth enabled. The C3 example uses `build-onboard/`. The XIAO uses `build-c6/`. Flash all three regions on a first install. For an already commissioned device keep the original keys.

```bash
export IDF_COMPONENT_MANAGER=1
source ../esp/v5.4/esp-idf/export.sh
idf.py -B build-onboard -G 'Unix Makefiles' -DSDKCONFIG="$PWD/build-onboard/sdkconfig" -DAGITATOR_DEVKIT=OFF reconfigure build
python tools/remote_profile.py
```

The last command creates missing keys under `~/.config/lab/agitator-01/` with owner-only permissions and prepares a temporary profile. Back them up securely. When replacing the board or changing its key, verify the USB port, close the monitor and disconnect motor power. Run `python tools/remote_profile.py --port /dev/cu.usbmodem1101`. The tool checks the flash layout, writes only `labnet`, verifies it and reboots. Wi-Fi credentials live in the `agitator/station` NVS record and the remote device key and setup key in `labnet`. Flash storage is plaintext. The old `wifi_paired` flag permits fallback to an existing verified ESP-IDF station profile until a new one is saved. Clearing `labnet` via [the USB tool](mqtt.md#provision-once-the-lab-is-ready) disables network operation but leaves station settings and presets on flash.

For the dedicated browser origin, point the `lab.polzaoil.ru` A record at the same public address as `frigate.polzaoil.ru`. On vidsrv, use the existing protected acme.sh installation, Yandex 360 DNS integration and renewal cron. Allow 20 minutes for the DNS challenge. Authoritative responses were still inconsistent after ten minutes on the first issue. Install the certificate in the directory already mounted by Nginx. The deploy playbook adds the lab virtual host when this certificate is present. These commands run on the server as root.

```bash
cd /root/.acme.sh
./acme.sh --issue --server letsencrypt --dns dns_yandex360 --dnssleep 1200 --keylength ec-256 -d lab.polzaoil.ru
./acme.sh --install-cert -d lab.polzaoil.ru --ecc \
  --key-file /opt/nginx/certs/lab.polzaoil.ru.key \
  --fullchain-file /opt/nginx/certs/lab.polzaoil.ru.fullchain.cer \
  --reloadcmd 'docker exec nginx nginx -t && docker exec nginx nginx -s reload'
```

Build on an ARM64 Mac with Go 1.25 or newer, Docker and Ansible. The playbook uses the existing inventory for connection details and checks the target host. It touches only this app and two marked blocks in the existing Nginx configuration. Nginx configuration validation precedes a graceful reload. The pre-install backup is `/opt/lab-agitator/nginx.before`. If a separate server deployment regenerates Nginx, reapply this playbook.

```bash
./remote/package.sh
ansible-playbook -i ../security_bot/video-server/ansible/inventory/hosts.yml remote/deploy.yml
```

The Mac keeps `operator.txt` as an offline seed for compatibility with the original USB profile. The provisioning tool derives `pairing.hex` from it. Only `pairing.hex` and `device.sha256` go into the private server configuration. Protect the seed, derived key and MQTT device key. If the seed or derived key is compromised, replace the seed, regenerate the profile, update the board by USB and redeploy. This invalidates previous browser cookies. Rotate `device.txt` too if the device credential was compromised. To take the panel offline, stop the `lab-agitator` container on vidsrv. Remove both marked agitator blocks from `/opt/nginx/nginx.conf` in place, test with `docker exec nginx nginx -t` and reload with `docker exec nginx nginx -s reload`. A server shutdown leaves motion running under local control.

## Local verification

```bash
clang++ -std=c++17 -Wall -Wextra -Werror -Imain tests/remote.cpp -o /tmp/check-remote
/tmp/check-remote
clang++ -std=c++17 -Wall -Wextra -Werror -Imain tests/pairing.cpp -o /tmp/check-pairing
/tmp/check-pairing
clang++ -std=c++17 -Wall -Wextra -Werror -Imain tests/pair_code.cpp -o /tmp/check-code
/tmp/check-code
clang++ -std=c++17 -Wall -Wextra -Werror -Imain tests/direct.cpp -o /tmp/check-direct
/tmp/check-direct
(cd remote && go test ./... && go vet ./... && go build -o /tmp/agitator-panel .)
work=$(mktemp -d)
npm install --prefix "$work" mqtt@5.18.1 playwright-core@1.66.1
"$work/node_modules/.bin/playwright-core" install chromium-headless-shell
NODE_PATH="$work/node_modules" node tests/panel.cjs /tmp/agitator-panel
```

The browser test starts a local process with disposable keys and a simulated MQTT device. It pairs two browsers independently, reloads and revokes a session, exercises encrypted Wi-Fi setup with a mock Bluetooth transport, checks that the Wi-Fi fields stay out of HTTP requests, and verifies all seven actions over both MQTT and simulated direct Bluetooth, including a browser without HTTP access after local authorization. Use free loopback ports 18440 and 18441. Never point a simulator at a commissioned controller's broker.
