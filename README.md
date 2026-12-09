# VEGA v1.3 Flight Computer
### Ignitia Rocket Lab · Tecnológico de Monterrey GDL

---

> *A simpler [IGNIS](https://github.com/IgnitiaRocketLab/IGNIS-v2-FlightComputer), designed and built by the new generation of the electronics division.*

---

## What is this?

VEGA is a simplified version of [IGNIS v2](https://github.com/IgnitiaRocketLab/IGNIS-v2-FlightComputer), Ignitia Rocket Lab's SRAD (Student Researched and
Developed) flight computer. It is designed by the newer members of the electronics division,
as a modular platform for small rockets and test flights. It is independent of the team's main
flight computer.

It flies the full mission from the pad to recovery: barometric and inertial sensing, apogee
detection, a single parachute deployment with a backup charge, LoRa telemetry to the MAGNIS
ground station, and flight data logging to microSD. Telemetry and logging stay on after landing,
so the team can track the rocket down.

---

## Hardware at a Glance

| Block | Component |
|---|---|
| MCU | ESP32-DevKitC-32E (ESP32-WROOM-32E) |
| RF Telemetry | RFM95W · 915 MHz LoRa · SMA antenna port (BWSMA-KE-Z001) |
| Barometer | BMP180 |
| IMU | MPU-6050 (GY-521 module) · 6-DOF |
| Storage | MicroSD (MSD-11-A) · SPI · card detect |
| Power | Dual AMS1117 series · VBAT → 5 V → 3.3 V · battery voltage monitoring |
| Battery | 9 V (one, or two in parallel) |
| Pyro | 2 channels, optically isolated (PC817) MOSFET deployment (NCE6005AR) with continuity sensing |
| Indicators | 3× WS2812B RGB · MLT-8530 piezo buzzer |
| Arming | Remove-before-flight pin on the battery line |
| PCB | Altium Designer · JLCPCB fabrication |

---

## System Architecture

```mermaid
flowchart TD
    BAT[VBAT<br/>9 V battery] --> RBF[RBF pin]
    RBF --> LDO5[AMS1117-5.0<br/>VBAT to 5 V]
    LDO5 --> LDO33[AMS1117-3.3<br/>5 V to 3.3 V]
    LDO33 --> RAIL33[3.3 V rail]

    RAIL33 --> MCU[ESP32-DevKitC-32E]
    RBF --> VMON[Battery voltage divider<br/>100k / 47k]
    VMON --> MCU

    RAIL33 --> BARO[BMP180 barometer]
    RAIL33 --> IMU[MPU-6050 IMU]
    BARO -- I2C --> MCU
    IMU -- I2C --> MCU

    MCU <-- SPI --> SD[MicroSD]
    MCU <-- SPI --> LORA[RFM95W LoRa<br/>915 MHz]
    LORA --> ANT[SMA antenna]

    MCU --> PYRO[2 × optically isolated<br/>pyro channels]
    RBF --> PYRO
    PYRO --> CONT[Continuity sensing]
    CONT --> MCU

    MCU --> IND[3 × WS2812B · piezo buzzer]
```

---

## Firmware

The flight firmware is in [`firmware/FC_Vega-v1/`](firmware/FC_Vega-v1/): one main sketch and one `.h` file per block.

**New to the code? Start with [`firmware/README.md`](firmware/README.md)**: the flight step by step, why each control exists, the rules we set, and what changed from IGNIS.

| File | What it does |
|---|---|
| [`FC_Vega-v1.ino`](firmware/FC_Vega-v1/FC_Vega-v1.ino) | `setup()` and the 50 Hz main loop |
| [`Config.h`](firmware/FC_Vega-v1/Config.h) | Pin map and every tunable constant |
| [`FlightData.h`](firmware/FC_Vega-v1/FlightData.h) | Shared data struct and flight states |
| [`Sensors.h`](firmware/FC_Vega-v1/Sensors.h) | BMP180 and MPU-6050 drivers, battery, continuity |
| [`FlightState.h`](firmware/FC_Vega-v1/FlightState.h) | Liftoff, burnout, apogee and landing detection |
| [`Pyro.h`](firmware/FC_Vega-v1/Pyro.h) | CH1 primary + CH2 backup deployment sequence |
| [`Persist.h`](firmware/FC_Vega-v1/Persist.h) | Flight record that survives a reset |
| [`Logger.h`](firmware/FC_Vega-v1/Logger.h) | CSV log on the microSD |
| [`Telemetry.h`](firmware/FC_Vega-v1/Telemetry.h) | LoRa packet for the MAGNIS ground station |
| [`Status.h`](firmware/FC_Vega-v1/Status.h) | LEDs and buzzer |

**Build:** Arduino IDE, board **ESP32 Dev Module** (Arduino-ESP32 core 3.x). The only library is
**LoRa** by Sandeep Mistry. The sensor and LED drivers are in the sketch, so nothing else needs installing.

**Pyro bench test:** [`firmware/tests/Vega_Fire_with_commands/`](firmware/tests/Vega_Fire_with_commands/Vega_Fire_with_commands.ino)
fires either channel, or the full CH1 → CH2 flight sequence, from the Serial Monitor after a 20 s
arming countdown. It reports continuity, VBAT sag during the pulse and the reset reason after a
reboot. Use a bulb or test load, never a charge.

**Barometer check:** [`firmware/tests/Vega_BMP180_check/`](firmware/tests/Vega_BMP180_check/Vega_BMP180_check.ino)
scans the I2C bus and prints the BMP180 chip ID, its factory calibration and raw readings, to tell a
sensor fault from a firmware fault.

**Pulley test (same flight firmware):** the flight thresholds (250 ms above 1.8 g for liftoff,
30 m before any pyro fires) cannot trigger on a 2.7 m pulley. With the board on the pad, open the
Serial Monitor at 115200 baud and type `pulley`. Liftoff then needs only 20 ms above 1.8 g, and
deployment only 1.5 m of peak altitude.

**How to tell the mode:**

| | Flight mode | Pulley mode |
|---|---|---|
| Sound on the pad | One short chirp every 3 s (ready) or three fast beeps every 1.5 s (alarm), always the same pitch | **Jingle Bells**, playing non-stop |
| LED3 while armed | Red | **Magenta** |
| Serial line | `ARMED \| ...` | `PULLEY ARMED \| ...` |
| Log column `pulley` | 0 | 1 |

**When pulley mode turns off:** the board always **starts in flight mode**. Pulley mode has to be
typed again after every power-on:

| What happens | Pulley mode |
|---|---|
| Battery connected or RBF inserted (power-on) | Off: starts in flight mode |
| EN button, or opening the Serial Monitor (resets the DevKit) | Off |
| Power cut (battery clip or header contact bouncing) | Off |
| Typing `flight` | Off |
| Brownout or watchdog reset (an e-match pulls the battery down) | **Stays on**: the board never lost power, the test continues |
| Unplugging the USB cable (battery connected) | **Stays on**: normally no reset (Jingle Bells confirms it) |

If you hear the chirp or the triple beep instead of Jingle Bells, the board is in flight mode
and a pull will not trigger anything. Type `pulley` again.

**During the test:**

- After each drop, once the board has been still at the bottom for 5 s (and at least 10 s after
  it fired), it re-arms by itself and Jingle Bells starts again. Wait for it before the next pull. All
  the pulls go into the same log file.
- Hold the board at the top for 3 s: after a brownout the board reboots in about 0.3 s, and it
  only fires again while it is still at least 1.5 m up.
- The pyro channels **really fire** at the top. Use test loads, or e-matches only where a fire
  is safe.

Replaying the December pulley logs through the firmware on a PC: flight mode never triggered,
and pulley mode detected the first pull of `VEGA_0022` and fired at the top.

### Flight sequence

`PAD_IDLE → ARMED → BOOST → COAST → APOGEE → DESCENT → LANDED`

- **Pad:** the RBF pin powers the board, so a powered board is **live pyro**. The board lets the BMP180 settle for 2.5 s, measures ground pressure for about 1 s, then waits for liftoff.
- **Liftoff:** ≥ 1.8 g for 250 ms, or a barometric climb ≥ 15 m/s for 150 ms if the IMU fails.
- **Apogee:** 4 falling altitude samples, 50 ms apart, after burnout. A 20 s timeout from burnout deploys anyway. Re-tune `APOGEE_TIMEOUT_MS` from OpenRocket before every flight.
- **Deployment:** same scheme as IGNIS v5.
  - CH1 (primary) fires a 500 ms pulse, and CH2 (backup, same parachute) fires as soon as CH1's pulse ends.
  - If a channel still reads continuity after its pulse, it is fired again, up to 3 attempts per channel.
  - Both gates are never on at the same time.
- **Interlock:** no channel fires unless the rocket climbed at least 30 m above the pad.
- **False liftoff:** if a "flight" peaks below 30 m (a jerk while loading the rail, a barometer glitch), VEGA goes back to ARMED without firing. It used to lock the pyro channels out, so the real launch would have found it already landed and nothing would deploy. In a PC replay, a 300 ms jerk on the pad followed by a 590 m flight deployed at apogee in 50 of 50 runs (0 of 50 before).
- **After landing:** the pyro channels are locked out. The microSD keeps logging at 1 Hz, LoRa keeps transmitting and the buzzer chirps every 2 s until the RBF is inserted again.

### Launch procedure

There is no software arming and no flight/test switch. Whenever the ESP32 has power it runs the
flight logic, and every power-on starts in **flight mode**. The RBF is the only arming device: with
the pins inserted the battery is disconnected and the board is off.

| Power | Meaning |
|---|---|
| RBF inserted, no USB | Off |
| USB only (VBAT reads ~2.2 V) | Uploading and bench checks. The flight logic runs, but the pyro channels **cannot fire**: the pyro circuit is powered from VBAT. The buzzer sounds the alarm (low battery). |
| RBF removed (battery connected, VBAT above 7 V) | **Ready to fly, pyro LIVE** |

There is deliberately no VBAT check that switches the flight logic off: an e-match pulls VBAT down
to about 5 V, and such a check could disable the flight computer right at deployment.

**Before launch day (in the lab):**

1. Upload the firmware. Nothing has to be changed for flight: pulley mode is cleared at every power-on.
2. Set `APOGEE_TIMEOUT_MS` in `Config.h` from OpenRocket (burnout-to-apogee time plus a margin). If
   the rocket goes faster than about Mach 0.7, a Mach lockout is needed first (not implemented yet).
3. Fresh batteries, microSD inserted, an e-match on CH1 and on CH2.
4. With the battery connected, check that the board gives the **ready** sound (one short chirp
   every 3 s). If it gives the **alarm** (three fast beeps every 1.5 s), the serial line on USB names the failed
   check, for example `ALARM: CH2 continuity`.
5. Assemble the rocket with the **RBF inserted**. The board is off from here on.

**At the launch site:**

1. Rocket on the rail, RBF still inserted.
2. Remove the RBF only when the launch is close: on a 9 V battery the board lasts a couple of hours
   at most. From this moment the board is **live pyro**.
3. Listen. One beep at power-on, then about 3.5 s to measure the ground (5 s if the last bench test
   ended in the middle of a "flight"), then:

   | Sound | Meaning | Action |
   |---|---|---|
   | One short chirp every 3 s | Ready (ARMED, everything OK) | Launch |
   | Three fast beeps every 1.5 s | Alarm: sensor, SD, LoRa, continuity or battery | Insert the RBF and check |
   | Jingle Bells | Pulley mode: should be impossible after a power-on | Insert the RBF and check |

4. MAGNIS should show the rocket in ARMED.
5. Nobody touches the flight computer again. Ignition (≥ 1.8 g for 250 ms) starts the flight.
   A knock on the rail that looks like a liftoff does not fire anything: it peaks below 30 m and
   the board goes back to ARMED.

**Scrubbed launch:** insert the RBF (the board turns off). Removing it again starts a fresh flight in
a new log file.

**After landing:** the buzzer chirps every 2 s and LoRa keeps transmitting to help find the rocket.
The pyro channels are locked out, but treat any charge that did not fire as live and insert the RBF
before handling the rocket. Each power-on writes a new file, so the flight is the highest-numbered
`VEGA_xxxx.CSV` (unless the board was powered again after landing).

> **Before the first launch:** LoRa is not starting on the current board (`LoRa=0`), so the buzzer
> stays in alarm and hides any other fault. Fix the RFM95W first. The brownout when an e-match fires
> (see Status) delays CH2 by about 0.5 to 1 s; a power hold-up or a 2S LiPo removes it.

### In-flight reset

At LASC 2026, IGNIS rebooted when the e-match fired. On reboot, it measured "ground" again in
the air and started a new log file. VEGA saves a flight record (flight state, ground pressure,
pyro attempts and log file number) in RTC memory and in flash. After any reset other than a
power-on (brownout, watchdog, crash), it continues the same flight:

| Reset during | VEGA continues as |
|---|---|
| Boost or coast | Coast: apogee is detected and the parachute deploys as normal |
| Descent | Descent: the sequence resumes. A channel that never fired is fired, and an intact e-match is retried, only while still ≥ 30 m above the pad |
| After landing | Landed: logging and telemetry only, pyro locked out |
| On the pad | Normal start: ground pressure is measured again |

The log continues in the same file. The `boot` and `reset_reason` columns show where the reset happened.

**Power cut in flight.** A power-on reset is what the RBF does on the pad, but it is also what a
battery contact that bounces does in flight (the pulley tests showed this). If the flash still
holds a flight in boost, coast or descent, VEGA reads the barometer for 1.5 s before deciding:

- **Still flying** (≥ 30 m above that flight's ground **and** climbing or falling at ≥ 3 m/s): it continues the flight as in the table above, in the same log file.
- **On the ground** (no motion, even if the weather changed the pressure since): it forgets the old flight and starts a new one.

The serial banner then says `RESUMED AFTER POWER LOSS`. While armed and in flight, the log is
saved to the microSD every 200 ms, so a power cut loses at most 0.2 s of data.

### Indicators

| LED | Meaning |
|---|---|
| LED1 | Sensors: green = BMP180 + MPU-6050, yellow = one, red = none |
| LED2 | Storage and radio: green = SD + LoRa, yellow = one, red = none |
| LED3 | State: white = measuring ground, **red = armed**, blue = boost/coast, orange = descent, green = landed, magenta = armed in pulley test mode |

On the pad, the buzzer makes one of two sounds, so the board can be checked from outside the rocket:

| Sound | Meaning |
|---|---|
| One short chirp every 3 s | **Ready:** armed, BMP180 + MPU-6050 + SD + LoRa OK, CH1 and CH2 continuity, battery ≥ 7.0 V |
| Three fast beeps every 1.5 s | **Alarm:** at least one of those checks failed |

The serial status line ends with `READY` or `ALARM:` followed by the first failed check, for example `ALARM: CH2 continuity`. The buzzer is silent in flight.

Both flight-mode sounds use a single pitch, and after landing the buzzer gives a 0.2 s beep every 2 s to help find the rocket. In pulley test mode the pad sound is **Jingle Bells** instead, playing non-stop (see the pulley test above). Flight mode never plays a melody.

### Telemetry

VEGA sends the same 98-byte packet as IGNIS on the MAGNIS `ROCKET` profile:

| Setting | Value |
|---|---|
| Frequency | 915 MHz |
| LoRa settings | SF9, BW 125 kHz, CR 4/5 |
| Sync word | 0x12 |
| CRC | On |
| Rate | One packet every 600 ms in flight, every 1 s on the pad and after landing |
| TX power | 20 dBm from liftoff to landing, 17 dBm on the pad and after landing |

The SX1276 datasheet limits +20 dBm to a 1% duty cycle, and VEGA transmits most of the time, so the
high-power mode is used only during the few minutes of flight.

VEGA has no GPS, so the GPS fields are empty. The last altitude and the signal strength at the ground station are what lead the team to the rocket.

### Pin map

| Net | GPIO | Net | GPIO |
|---|---|---|---|
| PYRO_CH1_GATE | IO27 | SD_CS | IO13 |
| PYRO_CH2_GATE | IO14 | SD_DETECT | IO32 |
| PYRO_CH1_CONT | IO35 | SNS_SPI SCK / MISO / MOSI | IO18 / IO19 / IO23 |
| PYRO_CH2_CONT | IO39 | RFM95W CS / RESET / INT | IO5 / IO17 / IO16 |
| VBAT_MON | IO34 | SNS_I2C SDA / SCL | IO21 / IO22 |
| BUZZER | IO25 | MPU6050_INT | IO33 (not used) |
| WS2812 | IO26 | | |

---

## Status

The first PCBs have arrived and assembly is in progress. The firmware compiles but has **not
been tested on hardware yet**. Nothing here is approved for flight.

- [x] Close the V1.3 hardware review.
- [x] Receive the first boards.
- [x] Write the flight firmware.
- [ ] Finish assembling the first boards.
- [ ] Bench validation: power, sensors, microSD logging, LoRa link to MAGNIS.
- [x] Pyro bench test (December 2026): both channels fired e-matches with the reduced gate drive, and the board did not reset on a 9 V battery (VBAT 8.4 V dropped to 5.2 V during the pulse).
- [ ] Pulley test (December 2026): the first run used the flight thresholds, so liftoff was never detected, and the board restarted at the jerks (power-on resets: battery or header contact).
- [x] Pulley test in pulley mode (`VEGA_0030`): liftoff and the top were detected and CH1 ignited its e-match. The e-match **browned out the board** (the LASC failure). The firmware resumed in descent in the same file, but CH2 did not fire because the reboot dropped pulley mode (fixed: pulley mode now survives a brownout).
- [x] CH2 backup on the pulley (`VEGA_0042`, burnt e-match on CH1): liftoff, top detection (0.24 s after the highest sample), CH1 pulsed into the open circuit, CH2 fired 0.5 s later and ignited its e-match. CH2 browned out the board; it rebooted in 0.3 s, stayed in pulley mode, continued in the same file, landed and re-armed by itself.
- [ ] Power hold-up for the logic, so an e-match cannot brown out the ESP32 (Schottky diode + 470–1000 µF ahead of the regulators, or a low-resistance battery such as a 2S LiPo).
- [ ] Confirm CH2 does not fire while the ESP32 boots with the battery already connected (IO14 boot glitch).
- [ ] BMP180 on the first board reads ~640 hPa and drifting instead of ~845 hPa. I2C, chip ID, calibration and temperature are fine, so the sensor itself is suspect (contamination after cleaning, or heat damage).
- [ ] Document the results and prepare flight validation.

**Hardware notes for the next revision**

- The gate optocouplers (U1, U3) have no series resistor. The firmware lowers the GPIO drive strength to compensate. Add a resistor on the next revision.
- The pyro channels and the regulators share VBAT. A sag while an e-match fires can reset the ESP32; the firmware now survives it, but a bulk capacitor or a separate pyro battery would prevent it.

**Planned:** a shorter, text-based telemetry packet (easier to read on a serial monitor and faster to send), together with a matching update to MAGNIS.

---

## Assembly · December 7, 2026

<table>
  <tr>
    <td width="50%"><img src="docs/ensamble/2026-12-07/ensamble-frente.jpg" alt="VEGA V1.3 front"></td>
    <td width="50%"><img src="docs/ensamble/2026-12-07/ensamble-reverso.jpg" alt="VEGA V1.3 back"></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/ensamble/2026-12-07/pcb-en-soporte.jpg" alt="PCB on the bench holder"></td>
    <td width="50%"><img src="docs/ensamble/2026-12-07/placas-en-horno.jpg" alt="Boards in the reflow oven"></td>
  </tr>
</table>

---

## Project Structure

```
VEGA-v1_FlightComputer/
├── VegaV1.3/                  Altium project (open Project_Group_VegaV1.3.DsnWrk)
│   ├── Main.SchDoc
│   ├── Power.SchDoc
│   ├── Sensors.SchDoc
│   ├── Storage.SchDoc
│   ├── LoRa.SchDoc
│   ├── Pyros.SchDoc
│   ├── status_indicators.SchDoc
│   └── VegaV1.3.PcbDoc
├── components/                Symbol and footprint libraries
├── firmware/
│   ├── FC_Vega-v1/            Flight firmware
│   └── tests/                 Bench test sketches
├── docs/
│   ├── VegaV1.3.pdf           Schematics
│   ├── VegaV1.3.step          3D model
│   ├── Componentes-Vega.xlsx  Parts list
│   └── ensamble/              Assembly photos
└── fabrication/
    └── GerberVega1.3.zip
```

Keep the folder structure when opening the design in Altium Designer.

---

## Design & Development

**Hardware Design:** Luis Lara · Julián Yáñez  
Electronics Division, Ignitia Rocket Lab

**Avionics & Electronics Lead:** [Emilio Guadarrama](https://github.com/Emilio-Guadarrama)  
Vice President, Ignitia Rocket Lab

## Team

**Ignitia Rocket Lab**  
Tecnológico de Monterrey, Campus Guadalajara

📧 ignitia.rocketlab@gmail.com

---

*VEGA is a fully student-designed system, built by the next generation of the team.*
