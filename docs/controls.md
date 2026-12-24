# Operator guide

![Layout A with timer reset, edits and presets](oled.png)

[Open the simulator](agitator.html) in a browser. Use arrows or the wheel, Enter for the encoder and Space for the separate run button. Browser presets use local storage and are independent of device flash.

## Front panel

**STOPPED and PAUSED allow holding current.** With A4988 EN grounded, the motor can stay hot and resist rotation whenever motor power is present. Use the motor supply cutoff to remove power.

- Turn to cycle through RPM, TIME, PRESETS and, during a run, PAUSE or RESUME. A short vertical line selects a row. Other selections appear at the top right.
- Click to edit the selected value. An inverted row indicates editing. Turn to change it and click again to finish. Hold the encoder for two seconds while selecting or editing a value to zero that value. When stopped, holding the knob on PRESETS opens [online pairing](remote.md#pair-online) if the controller is connected.
- **Tap the separate button to start, pause or resume.** Pressing it during PLAY freezes the clock and progress bar immediately and starts braking. This also exits preset browsing or cancels an unconfirmed time edit. Wait for PAUSED before tapping again to resume.
- **Hold the separate button for two seconds to stop.** This clears progress and restores the configured interval. Holding from STOPPED or PAUSED never starts rotation.
- Starting and resuming take effect on release. Choose a nonzero speed and leave the preset menu first. Starting from STOPPED in the time editor accepts the displayed value. Confirm edits with the encoder before resuming a paused run.
- You can also select PAUSE or RESUME and click the encoder. While PAUSED, changing RPM alone leaves the run paused.
- Power-up always starts **STOPPED**. Check the restored speed and interval before starting.

## Connection indicator

The small symbol between STOPPED, PLAY or PAUSED and the right-hand title shows network status.

| Symbol | Meaning |
| --- | --- |
| × | Offline, joining Wi-Fi or no saved network |
| One arc over a dot | Wi-Fi has an IP address. Waiting for time sync, the broker or a fresh server receipt |
| Two arcs over a dot | The control server confirmed a recent reading. The private telemetry profile checks only the MQTT connection |

For a new phone use [Bluetooth pairing](remote.md#pair-an-android-phone) at any time. To [add a remote browser](remote.md#pair-online), leave the stopped controller on the main screen and tap **Через интернет** on that browser. The OLED displays a code automatically. For manual pairing highlight PRESETS while stopped and hold the encoder for two seconds. Enter the three OLED digits in the browser. The display counts down for up to two minutes. Click the encoder to cancel. A press of Start/Stop during pairing dismisses the code and consumes the press.

## Remembering settings

Once a minute the controller checks the signed RPM and full timer interval. It saves them together only if they differ from the last successful save. This works during PLAY, PAUSED and STOPPED. Speed changes apply live. Confirm a TIME edit before it can be saved.

After a restart the controller restores those settings with a fresh timer. It never resumes motion or restores elapsed progress. With no valid saved settings, RPM and time start at zero. Changes made since the last minute check can be lost when power is removed. To keep a particular setup immediately, use [SAVE in a preset slot](#presets). The ten slots are independent of automatic saves.

## Temperature

The small number under RPM shows the probe reading in °C, rounded to one decimal place. It updates about once a second on the main screen, including while paused or editing. Dashes mean no current reading. The USB monitor also shows temperature while browsing presets. The probe is for monitoring only. It cannot stop the motor or disconnect power.

## Speed and timer

The large number is commanded RPM, with no shaft sensor. Positive requests CW, negative CCW. The default range is −150.0 to +150.0 RPM. Slow turns change 0.1 RPM per click. Fast turns change 1 RPM after six rapid increments. The drive changes by 0.1 RPM every 5 ms, nominally 20 RPM per second.

**Allow time for braking.** A normal stop or pause from 150 RPM takes about 7.5 seconds. The OLED shows SLOWING and the drive command as it approaches zero. The web panel says **Торможение**. The drive can still be turning. Wait for the shaft to come to rest. A two-second button hold starts braking on the initial press and changes the pending pause to a stop. A new start is blocked during braking. Use the independent motor power cutoff in an emergency.

**At 0.0 RPM in PLAY, the drive ramps down to zero and the clock keeps running.** This also applies when you zero RPM by holding the encoder. Turning to a nonzero speed restarts rotation automatically, even while editing. To reverse direction, turn through zero to the other sign. If the countdown expires at zero, the controller returns to STOPPED and requires a new start.

Time is HH:MM:SS up to 99:59:59. Slow turns adjust five seconds. Sustained turning at less than 160 ms between clicks advances by one minute, five minutes and eventually one hour. Reverse or slow down for fine adjustment. To clear 24:34:00, select TIME and hold the encoder for two seconds.

- A timed run shows LEFT and elapsed progress. At expiry the motor stops and the preset interval returns. The timer includes acceleration and braking. The controller starts braking before expiry. A 10-second run from rest can reach about 100 RPM even if set to 150. Allow more than 15 seconds to hold 150 RPM.
- A live time edit starts from remaining time. The old countdown continues until confirmation. Confirming a change starts a fresh interval and resets the bar. A click without changes keeps the old deadline. Expiry takes priority over an unfinished edit.
- Zero time means continuous rotation. Clearing time during operation keeps the motor running. ELAP counts total active time for this run, excluding pauses. The displayed hours wrap after 99, without stopping.

## Presets

Select PRESETS, click, turn through P1–P10 or BACK, and click the desired slot. From P1, turn two clicks counterclockwise to reach P10 via BACK. Turn to highlight an action in the bottom row and click to select it.

- **LOAD** appears first on every occupied slot. When stopped, click it to recall the saved speed and full interval. During PLAY or PAUSED, select STOP+LOAD to end the run and clear progress, or leave CANCEL selected to keep the run. Loading always leaves the controller stopped.
- **SAVE** stores signed speed and the full configured interval, including during a run. An empty slot offers SAVE and BACK. Replacing an occupied slot requires selecting OVERWRITE and clicking again. CANCEL is the default. SAVED confirms the write and SAVE ERROR means it failed.
- **BACK** returns to the slot list. Choose BACK in the slot list to exit. Presets survive normal restarts. A full flash erase removes them.
