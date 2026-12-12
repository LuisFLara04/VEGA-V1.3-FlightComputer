# VEGA v1.3 Flight Computer
### Ignitia Rocket Lab · Tecnológico de Monterrey GDL

---

> *A simpler [IGNIS](https://github.com/IgnitiaRocketLab/IGNIS-v2-FlightComputer), designed and built by the new generation of the electronics division.*

<p align="center">
  <img src="docs/images/avionics-bay.jpg" alt="VEGA v1.3 mounted and wired in the avionics bay" width="480"><br>
  <em>VEGA v1.3 fully assembled in the avionics bay</em>
</p>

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

VEGA came out of the recruitment challenge for the third generation of Ignitia's electronics
division: a series of Altium Designer exercises that build up to a complete board. The new members
then designed VEGA with the IGNIS schematics as a reference and advice from the electronics lead;
the design is their own.

More about the team and the project: [Ignitia Rocket Lab on Emilio Guadarrama's portfolio](https://emilio-guadarrama-portfolio.vercel.app/projects/ignitia).

---

## Flight Day · December 10, 2026

Ignitia Rocket Lab flew NAZTE, IGNIS, and HOPE, then launched IGNIS a second time. VEGA flew aboard all three rockets. The second IGNIS flight was its best to date.

| Flight | Rocket | Design altitude | Notes |
|---|---|---|---|
| 1 | NAZTE | ~300 m | Built by a team of new Ignitia members |
| 2 | IGNIS | 1 km | Ignitia's main rocket |
| 3 | HOPE | ~300 m | Built by a separate team of new Ignitia members |
| 4 | IGNIS | 1 km | Second launch of the day |

Mechanical failures prevented parachute deployment on the first three flights. An electronics failure prevented deployment on the fourth. The last microSD record was at 600 m. The team suspects high g-loads may have contributed to the electronics failure.

The VEGA unit from the first flight could not be salvaged. On the second flight, the board survived intact and only the ESP32 module was damaged. VEGA's modular design let the team return that board to service for two more flights.

<table>
  <tr>
    <td width="50%"><img src="docs/flight/2026-12-10/vega-integration.jpg" alt="VEGA installed inside the rocket"></td>
    <td width="50%"><img src="docs/flight/2026-12-10/ignis-on-the-pad.jpg" alt="Luis Lara and Julián Yáñez with IGNIS on the launch pad"><br><p align="center"><em>Luis Lara and Julián Yáñez, authors of VEGA</em></p></td>
  </tr>
</table>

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

The flight firmware is in [`firmware/FC_Vega-v1/`](firmware/FC_Vega-v1/): one main sketch and one
`.h` file per block. **[`firmware/README.md`](firmware/README.md) explains how it works**: the flight
step by step, why each control exists, the rules we set and what changed from IGNIS.

**Build:** Arduino IDE, board **ESP32 Dev Module** (Arduino-ESP32 core 3.x). The only library is
**LoRa** by Sandeep Mistry. Before each flight, set `APOGEE_TIMEOUT_MS` in `Config.h` from OpenRocket.

**Bench sketches** in [`firmware/tests/`](firmware/tests/): `Vega_Fire_with_commands` fires a channel
from the Serial Monitor (test load only), and `Vega_BMP180_check` tells a bad barometer from a firmware bug.

**Pulley test:** same flight firmware. Type `pulley` in the Serial Monitor on the pad: the board plays
Jingle Bells and LED3 turns magenta. Every power-on returns to flight mode. Details in the
[firmware README](firmware/README.md#pulley-test).

### Flight in short

`PAD_IDLE → ARMED → BOOST → COAST → APOGEE → DESCENT → LANDED`

- **Liftoff:** ≥ 1.8 g for 250 ms (or a barometric climb if the IMU fails).
- **Apogee:** 4 falling barometer samples, or a timeout. Nothing fires unless the rocket climbed ≥ 30 m.
- **Deployment:** CH1 fires 500 ms, then CH2 (backup, same parachute). An intact e-match is retried.
- **Resets:** a reset in flight (brownout, watchdog, even a power cut) continues the same flight in the same log file.
- **After landing:** pyro locked out; logging, telemetry and a locator beep keep going.

### Launch procedure

There is no software arming. The **RBF is the only switch**: pins in = board off, pins out = ready to
fly with **live pyro**. Every power-on starts in flight mode. On USB only (VBAT ~2.2 V) the pyro
channels cannot fire, so USB is safe for uploading and bench checks.

1. **In the lab:** upload the firmware, insert fresh batteries, the microSD and both e-matches. With the
   battery connected, check for the **ready** sound. Then assemble the rocket with the **RBF inserted**.
2. **At the launch site:** with the rocket on the rail, remove the RBF only when the launch is close
   (a 9 V battery lasts a couple of hours at most). Wait about 4 s and listen:

   | Sound | Meaning | Action |
   |---|---|---|
   | One short chirp every 3 s | Ready | Launch. Nobody touches the flight computer again. |
   | Three fast beeps every 1.5 s | Alarm: sensor, SD, LoRa, continuity or battery | Insert the RBF and check |
   | Jingle Bells | Pulley mode (should be impossible after a power-on) | Insert the RBF and check |

3. **Scrubbed launch:** insert the RBF. Removing it again starts a fresh flight in a new log file.
4. **Recovery:** follow the locator beep and the LoRa signal. Insert the RBF before handling the rocket
   and treat any unfired charge as live. The flight is the highest-numbered `VEGA_xxxx.CSV`.

### Indicators

| LED | Meaning |
|---|---|
| LED1 | Sensors: green = BMP180 + MPU-6050, yellow = one, red = none |
| LED2 | Storage and radio: green = SD + LoRa, yellow = one, red = none |
| LED3 | State: white = measuring ground, **red = armed**, blue = boost/coast, orange = descent, green = landed, magenta = armed in pulley mode |

Buzzer: the ready chirp, the alarm triple beep and Jingle Bells are on the pad only. The buzzer is
silent in flight and gives a 0.2 s beep every 2 s after landing. On USB, the serial line names the
failed check, for example `ALARM: CH2 continuity`.

### Telemetry

Same 98-byte packet as IGNIS on the MAGNIS `ROCKET` profile: 915 MHz, SF9, BW 125 kHz, CR 4/5, sync
word 0x12, CRC on. One packet every 600 ms in flight and every 1 s on the pad and after landing. TX
power is 20 dBm in flight and 17 dBm otherwise (the radio is rated for 20 dBm only at a low duty
cycle). VEGA has no GPS: the last altitude and the signal strength lead the team to the rocket.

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

**Notes for the next hardware revision:** add a series resistor to the gate optocouplers (U1, U3; the
firmware lowers the GPIO drive strength to compensate), and keep an e-match from pulling down the logic
supply (a Schottky diode + bulk capacitor ahead of the regulators, or a separate pyro battery).

---

## Build and Bring-up

### Assembly · December 7, 2026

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

### Powered on the bench

<p align="center">
  <img src="docs/images/bench-powered.jpg" alt="Assembled VEGA v1.3 powered on the bench with its status LEDs lit" width="360"><br>
  <em>Fully populated board, powered, with the three status LEDs lit</em>
</p>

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
│   ├── ensamble/              Assembly photos
│   ├── flight/                Flight day photos
│   └── images/                README photos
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
