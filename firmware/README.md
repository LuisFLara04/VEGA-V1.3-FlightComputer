# VEGA v1.3 Firmware

Flight software for the VEGA flight computer (ESP32-DevKitC-32E). It detects the flight, fires the
parachute charge at apogee, logs everything to the microSD and sends telemetry to the MAGNIS ground
station, from the pad until the rocket is recovered.

> **A powered board is a live pyro board.** There is no software arming. The RBF pin connects the
> battery: pins in = board off, pins out = ready to fly.

---

## Build and flash

- Arduino IDE, board **ESP32 Dev Module** (Arduino-ESP32 core 3.x).
- One library: **LoRa** by Sandeep Mistry. The BMP180, MPU-6050 and LED drivers are in the sketch.
- Open `FC_Vega-v1/FC_Vega-v1.ino` and upload over USB. Nothing has to be changed for flight.
- Before each flight, set `APOGEE_TIMEOUT_MS` in `Config.h` from OpenRocket.

## Code layout

One main sketch and one `.h` file per block:

| File | Job |
|---|---|
| `FC_Vega-v1.ino` | `setup()` and the 50 Hz loop: sensors → flight logic → pyro → log |
| `Config.h` | Pins and every number the firmware uses, each with its reason |
| `FlightData.h` | Flight states and the data shared by all blocks |
| `Sensors.h` | BMP180, MPU-6050, battery voltage, e-match continuity |
| `FlightState.h` | Liftoff, burnout, apogee and landing detection; pulley mode |
| `Pyro.h` | CH1 + CH2 firing sequence |
| `Persist.h` | Flight record that survives a reset |
| `Logger.h` | CSV file on the microSD |
| `Telemetry.h` | LoRa packet for MAGNIS |
| `Status.h` | LEDs and buzzer |

`tests/` has two bench sketches: `Vega_Fire_with_commands` (fire a channel by hand, with a test
load) and `Vega_BMP180_check` (tell a bad barometer from a firmware bug).

---

## The flight, step by step

`PAD_IDLE → ARMED → BOOST → COAST → APOGEE → DESCENT → LANDED`

| State | What happens | How it moves on |
|---|---|---|
| PAD_IDLE | RBF pulled: waits 2.5 s for the BMP180 to warm up, then measures ground pressure for 1 s | Ground measured |
| ARMED | Waits on the rail. Follows slow weather changes in the ground pressure | ≥ 1.8 g for 250 ms (or ≥ 15 m/s climb if the IMU is dead) |
| BOOST | Motor burning | Acceleration ≤ 1.3 g, or 4 s |
| COAST | Climbing without thrust | Altitude falls in 4 averaged samples, 50 ms apart (or 20 s timeout) |
| APOGEE | Checks the peak was ≥ 30 m, then starts the pyro sequence | Immediately |
| DESCENT | CH1 fires 500 ms, then CH2 fires 500 ms. Retries a channel whose e-match is still intact | Altitude steady within 2 m for 5 s |
| LANDED | Pyro locked out. Logs at 1 Hz, transmits, beeps every 2 s | Until the RBF goes back in |

Logging (50 Hz in flight) and telemetry never stop, from the pad until the battery is disconnected.

## Why each control exists

| Control | Why |
|---|---|
| Liftoff needs 1.8 g for **250 ms** | A knock or a hand jerk on the rail is shorter. A motor burn is longer. |
| No pyro fires unless the peak was **≥ 30 m** | The board can never fire on the pad or in someone's hands. |
| A "flight" that peaks below 30 m goes **back to ARMED** | A knock on the rail must not use up the flight. Otherwise the real launch finds the board already landed and nothing deploys. |
| Apogee needs **4 falling samples** in a row | One noisy barometer reading must not fire the charge early. In simulated flights it fired within 0.4 s of the real apogee, when the rocket is slowest. |
| **Apogee timeout** (20 s after burnout) | If the barometer fails, the parachute still comes out. Set it from OpenRocket. |
| **CH2 backup**, 0.5 s after CH1 | If CH1's e-match fails, CH2 still deploys. The 0.5 s gap means the two gates are never on together, so the battery only feeds one e-match at a time. |
| **Retry** while continuity is still there (max 3 per channel, 10 s window) | An e-match that didn't burn gets another chance. The limits stop it from firing forever. |
| **Landed** locks the pyro out | Nothing fires during recovery. |
| Ground measured **after a 2.5 s warm-up** | The BMP180 reads ~1.5 m low in its first second. |
| Barometer rejected if the temperature is stuck or out of range | A broken sensor must not report a believable but wrong altitude. |
| Gate pins at reduced drive strength | The gate optocouplers have no series resistor on this board revision. |

---

## Rules we established

1. **No software arming.** The RBF is the only switch. Every power-on starts in flight mode, ready to fly.
2. **USB only = safe.** VBAT reads ~2.2 V, and the pyro circuit has no power, so nothing can fire.
   There is deliberately no VBAT check to switch the flight logic off: an e-match pulls VBAT down
   to ~5 V, and such a check could disable the board right at deployment.
3. **A reset in flight never restarts the flight.** The flight record (state, ground pressure, pyro
   attempts, log file) is saved in RTC memory and flash. After a brownout or a crash the board
   continues where it was, in the same log file:

   | Reset during | Continues as |
   |---|---|
   | Boost or coast | Coast: apogee detected as normal |
   | Descent | Descent: unfired channels fire, intact e-matches are retried, only while still ≥ 30 m up |
   | After landing | Landed: logging and telemetry only |
   | On the pad | New ground measurement |

4. **A power cut in flight resumes only if the rocket is clearly flying.** A power-on reset normally
   means "new flight". If the record says the board was flying, it first reads the barometer for
   1.5 s and resumes only if it is ≥ 30 m above the saved ground **and** moving at ≥ 3 m/s. On the
   pad neither is true, even if the weather changed, so an old flight can never be resumed there.
5. **Save often.** The SD file is flushed every 200 ms from ARMED to DESCENT (100 ms around the
   pyro), so a power cut loses at most 0.2 s.
6. **Pulley mode is only for ground tests.** Type `pulley` in the Serial Monitor on the pad: liftoff
   needs 20 ms, deployment 1.5 m, and it re-arms itself after each drop. Every power-on returns to
   flight mode. Only a brownout keeps it (so the test goes on after an e-match dip).
7. **Sounds tell the mode.** Flight mode never plays a melody. Pulley mode always plays Jingle Bells.

| Sound on the pad | Meaning |
|---|---|
| One short chirp every 3 s | Flight mode, ready |
| Three fast beeps every 1.5 s | Flight mode, alarm: sensor, SD, LoRa, continuity or battery (the serial line says which) |
| Jingle Bells, non-stop | Pulley test mode |
| 0.2 s beep every 2 s (after landing) | Locator |

LED3: white = measuring ground, red = armed, magenta = armed in pulley mode, blue = boost/coast,
orange = descent, green = landed.

---

## Pulley test

The flight thresholds cannot trigger on a 2.7 m pulley, so the same firmware has a pulley mode.

1. Power the board (battery + USB), open the Serial Monitor at 115200 baud and type `pulley`.
   Jingle Bells starts and LED3 turns magenta. The USB cable can then be unplugged.
2. Pull hard, **hold the board at the top for 3 s**, then let it drop. The music stops at the pull.
3. Wait until Jingle Bells starts again (5 s still at the bottom, at least 10 s after firing):
   it has re-armed for the next pull. All the pulls go into the same log file.

The channels **really fire** at the top: use test loads, or e-matches only where a fire is safe.

| What happens | Pulley mode |
|---|---|
| Power-on: battery or RBF, EN button, opening the Serial Monitor, a power cut | **Off**: back to flight mode |
| Typing `flight` | Off |
| Brownout or watchdog reset (an e-match pulling the battery down) | **Stays on**: the board never lost power |
| Unplugging the USB (battery connected) | Stays on |

No Jingle Bells = flight mode, and a pull will not trigger anything: type `pulley` again. In the
log, the `pulley` column is 1 in pulley mode.

---

## What changed from IGNIS

VEGA keeps the IGNIS flight thresholds (from the `IGNIS_FC_heavy_13` flight data, including the
30 m interlock), the CH1 + CH2 backup scheme of IGNIS v5 and the MAGNIS telemetry packet (98 bytes,
`ROCKET` profile). "IGNIS" below is the LASC code (v2.2) and the untested v5 code (heavy_13).

| IGNIS | VEGA | Why |
|---|---|---|
| v2.2, on a test flight: a reset in flight restarted everything. It rebooted when the e-match fired, measured "ground" again in the air and opened a new log file, so the descent was lost. v5 added a resume kept in RTC memory only. | The flight record is kept in RTC memory **and** flash, so it also survives a brownout: same flight, same ground, same file. | The reset on that test flight. |
| A power-on reset always started a new flight. | Resumes after a barometer check (rule 4). | Battery contacts bounce under shock (seen on the pulley). |
| Ground test mode was a compile switch (`GROUND_TEST_MODE`): reflash for the test, reflash for flight. | Pulley mode is typed on the pad and cleared by every power-on. | No risk of flying with test thresholds. |
| The log file was closed at landing. | Logging (1 Hz) and telemetry keep going after landing. LoRa at 20 dBm in flight, 17 dBm otherwise. | No GPS on VEGA: the radio signal is how we find the rocket. 20 dBm only in flight because the radio is rated for it only at a low duty cycle. |
| GPS, RadioHead and NeoPixel libraries (v5 also Wi-Fi/OTA). | Only the LoRa library. Sensor and LED drivers written in the sketch. | Fewer dependencies, nothing that can block the loop. |
| A melody when armed. | Ready/alarm pad self-check by sound. | The board is closed inside the rocket and nobody touches it after the RBF. |
| One large sketch. | One `.ino` and one `.h` per block, all numbers in `Config.h`. | Easier to review and maintain. |

Two fixes came from VEGA's own testing: a "flight" that peaks below 30 m now goes back to ARMED (the
first VEGA version locked the pyro out there), and the ground is measured after the BMP180 warm-up.

---

## Testing that was done

| Test | Result |
|---|---|
| Pyro bench (`Vega_Fire_with_commands`) | Both channels fired e-matches |
| Pulley, CH1 e-match (`VEGA_0030`) | Liftoff and top detected, CH1 ignited. The board browned out and resumed correctly. |
| Pulley, CH2 only (`VEGA_0042`) | CH1 pulsed into an open circuit, CH2 fired 0.5 s later and ignited. Brownout, resumed, landed, re-armed. |
| PC replays of the logs and of simulated flights | A false liftoff followed by a real flight deploys at apogee in 50 of 50 runs. |

## Known issues

- **Brownout when an e-match fires.** The firmware recovers, but CH2 comes out up to ~1 s late and
  ~0.5 s of data is lost. Fix in hardware: a Schottky diode + 470–1000 µF ahead of the regulators, or
  a 2S LiPo instead of 9 V batteries.
- **LoRa:** the December bench board showed `LoRa=0` (the RFM95W did not start). Confirm that MAGNIS
  receives before closing the rocket; otherwise the pad sound is always the alarm and hides any other fault.
- **No Mach lockout.** Needed if the rocket goes faster than about Mach 0.7.
- **9 V battery life** on the pad is a couple of hours at most. Pull the RBF late.
