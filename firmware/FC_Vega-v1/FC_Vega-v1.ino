/*
  =============================================================================
  VEGA v1.3 Flight Computer: FC_Vega-v1.ino
  Ignitia Rocket Lab. ESP32-DevKitC-32E, Arduino-ESP32 core 3.x.

  HANDLE A POWERED BOARD AS LIVE PYRO. Arming is the RBF pin (it connects the
  battery). There is no software arm or disarm step: once this code runs, the
  pyro channels can fire after liftoff and apogee are detected.

  Arduino IDE: board "ESP32 Dev Module". Library: "LoRa" by Sandeep Mistry.
  Everything else (BMP180, MPU6050, WS2812B) is in this folder.

  Files
    Config.h       pins and every tunable constant
    FlightData.h   the shared data struct and flight states
    Sensors.h      BMP180, MPU6050, battery, continuity
    FlightState.h  state machine: liftoff, burnout, apogee, landing
    Pyro.h         CH1 primary + CH2 backup deployment sequence
    Persist.h      flight record that survives a reset (RTC + flash)
    Logger.h       CSV on the microSD
    Telemetry.h    LoRa packet for the MAGNIS ground station
    Status.h       LEDs and buzzer

  Loop: every 20 ms read sensors -> flight logic -> pyro -> SD row.
  Telemetry every 600 ms in flight (1 s on the pad and after landing).
  Logging and telemetry never stop, including after landing.

  In-flight reset (seen on an IGNIS test flight): any reset other than power-on reloads the
  flight record and continues the same flight: same ground reference, same log
  file, same pyro attempt counts. A power-on reset (power cut) continues it too,
  but only if the barometer shows the rocket is still high and moving.
  See Persist.h, stillFlying() and flightResume().
  =============================================================================
*/
#include <Arduino.h>
#include <SPI.h>
#include <esp_system.h>
#include "Config.h"
#include "FlightData.h"
#include "Persist.h"
#include "Sensors.h"
#include "Pyro.h"
#include "FlightState.h"
#include "Logger.h"
#include "Telemetry.h"
#include "Status.h"

static FlightData fd;
static uint32_t lastTickMs = 0;
static uint32_t lastTlmMs = 0;
static uint32_t lastPrintMs = 0;

void setup() {
  pyroInitSafe();                       // FIRST: both pyro gates LOW

  Serial.begin(115200);
  delay(50);

  fd.resetReason = (uint8_t)esp_reset_reason();
  bool resume = loadRecord(fd.resetReason, fd.bootCount);

  // Shared SPI bus: both chip selects high before anything talks on it.
  pinMode(SD_CS_PIN, OUTPUT);   digitalWrite(SD_CS_PIN, HIGH);
  pinMode(LORA_CS_PIN, OUTPUT); digitalWrite(LORA_CS_PIN, HIGH);
  SPI.begin(SPI_SCK_PIN, SPI_MISO_PIN, SPI_MOSI_PIN);

  statusBegin();
  sensorsBegin();

  // Power cut in flight (power-on reset with an in-flight record): resume only
  // if the barometer says we are still high and moving. Takes ~1.5 s.
  bool powerLossResume = false;
  if (!resume && havePowerLossRecord) {
    powerLossResume = stillFlying(fd, powerLossRecord.groundPa);
    resolvePowerLoss(powerLossResume);
    resume = powerLossResume;
  }

  if (resume) {
    for (int k = 0; k < 3; k++) gyroBias[k] = record.gyroBias[k];
    flightResume(fd);                   // also handles a reset on the pad
  } else {
    calibrateGyro();
    for (int k = 0; k < 3; k++) record.gyroBias[k] = gyroBias[k];
    fd.state = STATE_PAD_IDLE;
  }

  loggerBegin(fd);
  telemetryBegin(fd);
  saveRecord();

  Serial.println();
  Serial.printf("=== VEGA v1.3 FC %s | boot %lu | reset %s | %s ===\n", VEGA_FW_VERSION,
                (unsigned long)fd.bootCount, resetReasonName(fd.resetReason),
                powerLossResume ? "RESUMED AFTER POWER LOSS" : resume ? "RESUMED" : "NEW FLIGHT");
  Serial.printf("BMP180=%d MPU6050=%d SD=%d LoRa=%d | CH1 cont=%d CH2 cont=%d | VBAT %.2f V\n",
                baroPresent, imuPresent, fd.sdLogging, fd.loraOk,
                digitalRead(PYRO1_CONT_PIN), digitalRead(PYRO2_CONT_PIN),
                analogReadMilliVolts(VBAT_PIN) * VBAT_DIVIDER / 1000.0f);
  if (fd.pulleyMode)
    Serial.println("!!! PULLEY TEST MODE (kept through a brownout). NOT FOR FLIGHT. Type 'flight' or power-cycle. !!!");
  else
    Serial.println("FLIGHT MODE. Pulley test: type 'pulley' here on the pad (every power-on returns to flight mode).");
  Serial.println("!!! Board powered = PYRO LIVE !!!");

  if (!resume) tone(BUZZER_PIN, BUZZER_FREQ_HZ, 150);
  enableLoopWDT();                      // a hung loop resets and resumes the flight
}

void loop() {
  uint32_t now = millis();

  if (now - lastTickMs >= TICK_MS) {
    lastTickMs = now;
    fd.ms = now;
    FlightState before = fd.state;

    readSensors(fd);
    bool firePermitted = flightUpdate(fd);
    pyroUpdate(fd.ms, fd, firePermitted);
    loggerWrite(fd, fd.state != before, pyroWindowOpen(fd.ms));
  }

  loggerMaintain(fd);

  uint32_t tlmEvery = fd.state <= STATE_ARMED ? TLM_PAD_MS
                    : fd.state == STATE_LANDED ? TLM_LANDED_MS
                    : TLM_FLIGHT_MS;
  if (now - lastTlmMs >= tlmEvery) {
    lastTlmMs = now;
    telemetrySend(fd);
  }

  statusUpdate(fd, baroPresent, imuPresent);
  handleSerialCommands(fd);

  if (now - lastPrintMs >= SERIAL_STATUS_MS) {
    lastPrintMs = now;
    const char* alarm = padCheck(fd, baroPresent, imuPresent);
    char pad[48] = "";
    if (fd.state <= STATE_ARMED) snprintf(pad, sizeof pad, " | %s%s", alarm ? "ALARM: " : "READY", alarm ? alarm : "");
    Serial.printf("%s%s | AGL %.1f m (max %.1f) | v %.1f m/s | %.2f g | %.0f Pa %.1f C | VBAT %.2f V | "
                  "cont %d%d | att %u/%u | SD %d | LoRa %d%s\n",
                  fd.pulleyMode ? "PULLEY " : "", stateName(fd.state), fd.aglM, fd.maxAglM, fd.baroVelMps, fd.accelG, fd.pressurePa,
                  fd.baroTempC, fd.vbat, fd.cont1, fd.cont2, fd.attempts1, fd.attempts2, fd.sdLogging,
                  fd.loraOk, pad);
  }
}
