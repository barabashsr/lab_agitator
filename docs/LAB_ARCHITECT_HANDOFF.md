# Lab core • archived proposal for the project architect

**Project on hold.** The owner is considering reusing Polza SCADA. The proposal below describes the earlier dedicated-server design. The standalone [remote operator panel](remote.md) now runs on vidsrv and has its own broker and control profile. See the [current handoff](HANDOFF.md) for the actual installation.

**First deliverable** — In a new repository, build a small working path from one agitator through a private MQTT broker to a phone-friendly status page and a saved experiment. Use the supplied [five-message recording fixture](examples/agitator-v1.ndjson) and [MQTT v1 contract](mqtt.md) immediately. The dedicated server can arrive later.

## Owner decisions

- Use a **new dedicated Mercury with 4 GB RAM**. The production Frigate server and existing Raspberry Pi stay independent. No changes to either system and no shared broker, credentials or camera database.
- The lab owns its records. An experiment journal should combine procedure, measurements, findings and the corresponding camera footage. Make it accessible on Android and desktop both on-site and away.
- Run a separate Frigate instance on this Mercury for live observation and replay. Preserve quiet periods during experiments. Video is useful even when there is no detectable motion.
- Allow a later discussion of selected results with a model such as DeepSeek. Keep ordinary lab work available during an internet or model outage.
- **Telemetry only in this phase.** The owner wants full remote operation eventually. Keep that as a separate engineering decision. The private lab profile has no command interface. The separate [vidsrv profile](mqtt-control.md) supports remote commands.

The architecture below is a proposed starting point. No lab server, broker, accounts, remote entry point, camera or AI provider has been deployed.

## Prototype at the time of this proposal

The ESP32-C3 SuperMini controls an A4988 from the local front panel. It has signed speed, pause, continuous and timed operation, ten presets and a once-per-minute settings check. After a reset it restores settings and stays stopped. The DS18B20 is currently absent. The driver enable is wired to ground. There is no shaft feedback, motor power sensor or guard input.

Firmware `36a8db2` was flashed and verified with motor power disconnected. It is intentionally unprovisioned. A host test used the firmware serializer, a temporary Mosquitto broker and mutually authenticated TLS. It exercised the publisher and reader permissions and an offline will. Actual ESP32 radio, time sync, TLS and reconnect behavior still need a lab network test. [Device status](HANDOFF.md) · [Provisioning and contract](mqtt.md)

## Suggested system boundary

```text
ESP32 on lab Wi-Fi ── MQTT over mutual TLS ──> Mosquitto ──> lab-core ──> SQLite
                                                             │         + files
Lab camera ── private stream ──> Frigate ──> recording SSD    │
                                   └── live / replay ────────┤
Android or desktop ── private VPN when away ── HTTPS ────────┘
                                lab-core ── reviewed export ──> optional LLM API
```

Start with one ARM64 Compose deployment. Keep Mosquitto, the application and Frigate independently restartable. A single application can handle MQTT ingestion, migrations, an HTTP API, server-sent status updates and a responsive installable web app. Use SQLite with one writer and bounded batches, plus a directory for attachments and pinned clips. Keep Frigate's own database separate. Add a larger database only after measuring the workload.

**Remote access.** Terminate a private VPN such as WireGuard on a suitable gateway or the new Mercury. Use the site's static IP for the VPN if needed. Expose only the authenticated HTTPS app to users over the private connection. Keep MQTT, camera streams, Frigate admin and databases off the public internet. Separate viewer, journal editor and administrator permissions. Require strong login, revoke sessions and record changes. Never put broker or camera secrets in the browser.

**Device network.** The Mercury can use Ethernet to a router with a 2.4 GHz access point for the ESP32. Provide private DNS, DHCP and reachable NTP. Give the lab its own CA. Allow the device to publish only its two topics. Give the collector read-only access. Keep the CA signing key outside the server. Document certificate expiry, renewal and revocation. No port forwards to the device.

## Design for the 4 GB machine

The local board notes suggest a V2 `slam-germes` / Hermes RK3588-family board. Only memory size is confirmed for this purchase. Check model, device tree, ARM64 OS, recovery path, available RAM, eMMC capacity, Ethernet, cooling and SSD stability on arrival. The reference notes list different storage capacities. Do not assume the previous Frigate host's boot image or video devices will work here. If available, read `security_bot/mercury/BOARD-SPECS.md` and `security_bot/video-server/` as local references only.

| Proposed initial budget | Starting target | Check on hardware |
|---|---:|---|
| OS, networking and container runtime | 768 MiB | Baseline after cold boot |
| Broker, app, SQLite and HTTPS | 512 MiB | Ingestion plus simultaneous phone and desktop views |
| Frigate and its video processes | 1536 MiB | One camera recording with live view and replay |
| Remaining nominal memory | 1280 MiB | Allow for hardware reservations, shared memory, filesystem cache and peaks |

These are planning targets. Measure available memory, swap, OOM events, temperature, dropped frames, recording gaps, write rates and ingestion latency during a 24-hour trial. Include a camera restart and simultaneous replay. Defer local LLM inference and object detection. If pressure appears, reduce the preview stream, check decode acceleration and bound video workloads before adding services.

Start with one camera that provides a compatible main stream for continuous recording and a lower resolution preview. Verify actual codecs, browser playback and hardware acceleration on this board. Use a pinned Frigate version and its supported playback/export interface. Keep timestamps in UTC and display the operator's timezone. Use a separate recording SSD. Frigate stores recordings in UTC and supports continuous retention directly from the camera stream. [Frigate recording and retention](https://docs.frigate.video/configuration/record/)

**Storage sizing.** Decimal GB per day ≈ average megabits per second × 10.8. One 4 Mb/s stream uses about 43.2 GB/day or 302.4 GB in seven days before headroom, pinned clips and backups. Measure the actual bitrate. A 500 GB SSD is a starting option for that example. Confirm the retention period and reserve space for valuable clips. Refuse to start recording onto the OS disk if the SSD mount is missing. Alert on low space and keep journal writes available.

## First user journey and records

1. **Prepare.** Create an experiment with a UUID, operator, title, objective, sample or batch, method revision, materials, intended settings and units. Select equipment and a camera. Experiments may contain multiple runs, replicates or no device data.
2. **Observe.** Start on the physical panel. Display state, signed target RPM, timer, optional temperature, sample age and camera health on the phone. Show a missing probe as unavailable. Show a stale stream explicitly. Keep the last reading timestamp visible.
3. **Record.** Add timestamped observations, numeric measurements with units, attachments and conclusions. Link a detected run to an experiment or leave it unassigned for review. Allow operator corrections with author, time and previous value. Keep original samples immutable.
4. **Review.** Open a timeline with settings, pauses, missing intervals and notes. Selecting a time opens the corresponding video. Save camera ID, UTC interval, measured offset, archive status and a stable media reference. Mark gaps and expired footage. Export selected evidence before rolling retention deletes it and keep a checksum with the journal.
5. **Export.** Download a readable report and CSV/JSON data with units, time basis, gaps, attached evidence and provenance. Test restoring them on a clean installation.

### Ingestion rules that affect the science

- Validate the topic identity and schema version. Store the original message, device timestamp, server receipt time and uptime. Deduplicate on `(device, boot, seq)`. Keep out-of-order data from rolling the live display backward. Show stale status after five seconds without fresh data, even if retained availability says online.
- Associate a run with `(device, boot, run)` for nonzero run numbers. A pause and resume belong to one run. A stopped observation closes an open run only once. Further stopped samples can contain edits for a future run. A reboot or missing boundary leaves an incomplete run. Avoid inventing missing events, exact finish time or stop reason.
- RPM is a setpoint. Pulses count commands. Neither confirms rotation. PLAY at zero RPM advances the clock. Pause freezes progress. At stop the controller clears both elapsed counters. Preserve the final observed active sample and label duration uncertainty. The sensor is optional.
- No history is replayed after an outage. Sequence gaps, time gaps and clock jumps all matter. Synchronize server and camera clocks and measure video alignment with a visible timed action. For unattended, audit-grade capture, agree on a future durable event protocol before promising exact boundaries.
- At one observation per second, one always-connected controller produces about 86,400 samples per day. Measure database growth including indexes. Agree on raw data retention separately from video retention and experiment archives.

## Delivery sequence and acceptance

| Stage | Build | Demonstrate before expanding |
|---|---|---|
| 1 · Laptop | New `lab-core` repo, private development broker, collector, schema migrations, experiment form and mobile status page | Replay the fixture twice. Store five distinct observations, one run, one pause, a null first temperature and a closed run. Use a test clock for historical data. Repeat with dropped, reordered and duplicate samples and a new boot. |
| 2 · Mercury | Identify and back up the new board, deploy pinned services, configure DNS, NTP, TLS, backups and private access | Cold boot, encrypted off-host backup and clean restore. Test the phone over mobile data via VPN. Verify an unauthorized client cannot read or publish. |
| 3 · Instrument | Issue a certificate for `agitator-01`, then use the [USB guide](mqtt.md#provision-once-the-lab-is-ready) with VMOT off | Compare local controls and USB with telemetry. Interrupt Wi-Fi, NTP on cold boot and the broker. Confirm responsive controls, visible gaps and clean recovery. Check motion timing separately under network load. |
| 4 · Camera | Add Frigate on the dedicated host, continuous retention, playback links and pinned exports | Open a journal observation in a matching clip. Test a quiet interval, storage outage, disk pressure and expiry. Run the 24-hour load trial. |
| 5 · Discussion | Add a provider adapter and an explicit, reviewable selection of journal data | A user previews exactly what leaves the lab. Answers cite experiment IDs and observations. Journal work continues if the provider is unavailable. |

Back up SQLite with a consistent database snapshot, attachments, selected video evidence, configuration and a recovery inventory to a separate encrypted destination. Run restore drills. Keep service secrets out of the repository, logs and exports. Alert on stale feeds, clock drift, failed backups, certificate expiry and unavailable storage.

**LLM boundary.** Start with a server-side provider API such as DeepSeek only after the owner accepts the provider and data terms. Default to no uploads. Send approved, minimized excerpts on request. Exclude credentials, unrelated experiments and raw video by default. Record the model, time, source revisions, approved prompt and answer in a separate discussion thread. Treat imported notes and model output as untrusted text. Require human acceptance before adding any conclusions to the journal. Grant no actuation tools.

**Later remote control.** Before enabling it, review mechanical guarding, an independent local power cutoff, deliberate local arming, loss-of-link behavior and local stop priority. Design separate command permissions, short expiry, replay protection, idempotent acknowledgements, explicit confirmation and an audit log. Never retain or replay start commands. A camera feed cannot establish that the rotating wire is clear. No command topics are part of the private telemetry profile.

## Decisions for the first planning meeting

Confirm the board revision and recovery method, camera model and stream formats, retention and clip policy, SSD and backup destination, VPN endpoint and user roles. Collect one real paper experiment or spreadsheet to design the first journal template. Defer provider selection and motion authorization until their respective reviews. None of these decisions blocks the laptop prototype.
