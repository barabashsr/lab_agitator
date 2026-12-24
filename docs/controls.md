# Operator guide

![Layout A with timer reset, edits and presets](oled.png)

[Open the simulator](agitator.html) in a browser. Use arrows or the wheel, Enter for the encoder and Space for Start/Stop. Browser presets use local storage and are independent of device flash.

## Front panel

**STOPPED and PAUSED allow holding current.** With A4988 EN grounded, the motor can stay hot and resist rotation whenever motor power is present. Use the motor supply cutoff to remove power.

- Turn to cycle through RPM, TIME, PRESETS and, during a run, PAUSE or RESUME. A short vertical line selects a row. Other selections appear at the top right.
- Click to edit the selected value. An inverted row indicates editing. Turn to change it and click again to finish. Hold the encoder for two seconds while selecting or editing a value to zero that value. Other menu entries ignore holds.
- Press Start/Stop to start at a nonzero speed from the main screen. During a run, including pause and preset browsing, it stops STEP pulses and restores the configured interval. Starting in the time editor accepts the displayed value. Exit preset browsing before starting.
- Select PAUSE and click to freeze the countdown and stop STEP pulses. Select RESUME and click to continue. With zero RPM, first choose a nonzero speed.
- Power-up always starts stopped at zero speed and time. No preset loads automatically.

## Temperature

The small number under RPM shows the probe reading in °C, rounded to one decimal place. It updates about once a second on the main screen, including while paused or editing. Dashes mean no current reading. The USB monitor also shows temperature while browsing presets. The probe is for monitoring only. It cannot stop the motor or disconnect power.

## Speed and timer

The large number is commanded RPM, with no shaft sensor. Positive requests CW, negative CCW. The default range is −99.9 to +99.9 RPM. Slow turns change 0.1 RPM per click. Fast turns change 1 RPM after six rapid increments. Speed changes apply immediately with an acceleration ramp. Reaching zero during rotation pauses the run. To reverse, continue past zero, finish editing and select RESUME.

Time is HH:MM:SS up to 99:59:59. Slow turns adjust five seconds. Sustained turning at less than 160 ms between clicks advances by one minute, five minutes and eventually one hour. Reverse or slow down for fine adjustment. To clear 24:34:00, select TIME and hold the encoder for two seconds.

- A timed run shows LEFT and elapsed progress. At expiry the motor stops and the preset interval returns. The timer includes acceleration.
- A live time edit starts from remaining time. The old countdown continues until confirmation. Confirming a change starts a fresh interval and resets the bar. A click without changes keeps the old deadline. Expiry takes priority over an unfinished edit.
- Zero time means continuous rotation. Clearing time during operation keeps the motor running. ELAP counts total active time for this run, excluding pauses. The displayed hours wrap after 99, without stopping.

## Presets

Select PRESETS, click, turn through P1–P5 or BACK, and click the desired slot. Choose SAVE to store signed speed and the full configured interval. Saving is allowed mid-run. An occupied slot requires selecting OVERWRITE and clicking again. CANCEL is the default. LOAD appears only for occupied slots while stopped and never starts motion. BACK returns to the slot list. SAVED confirms the write and SAVE ERROR means it failed. Presets survive normal restarts. A full flash erase removes them.
