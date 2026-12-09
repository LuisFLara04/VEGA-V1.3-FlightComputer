// =============================================================================
// VEGA v1.3 Flight Computer: Logger.h
// CSV log on the microSD. One file per flight: /VEGA_<n>.CSV.
// After an in-flight reset the same file is reopened in append mode, so the
// whole flight stays in one file; the boot and reset_reason columns show
// where the reset happened (time_ms restarts from 0 at each boot).
// The file is never closed: after landing it keeps logging at 1 Hz until the
// RBF/battery is removed. Flushed every 200 ms from ARMED to DESCENT (a power
// cut loses at most 0.2 s), every second otherwise, 100 ms in the pyro window.
// =============================================================================
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include "Config.h"
#include "FlightData.h"
#include "Persist.h"

static File     logFile;
static char     logPath[24] = "";
static uint32_t lastFlushMs = 0;
static uint32_t lastMountTryMs = 0;
static uint32_t lastLandedLogMs = 0;

static const char CSV_HEADER[] =
  "time_ms,boot,reset_reason,state,agl_m,max_agl_m,baro_vel_mps,alt_m,pressure_pa,baro_temp_c,"
  "baro_valid,accel_g,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps,imu_temp_c,imu_valid,vbat_v,"
  "cont1,cont2,attempts1,attempts2,gate1,gate2,lora_ok,pulley";

// Opens record.logIndex if set (resume), otherwise the next free index.
static bool loggerOpen() {
  if (!SD.begin(SD_CS_PIN, SPI, SD_SPI_HZ) || SD.cardType() == CARD_NONE) {
    SD.end();
    return false;
  }
  if (record.logIndex == 0) {
    for (uint16_t i = 1; i < 10000; i++) {
      snprintf(logPath, sizeof(logPath), "/VEGA_%04u.CSV", i);
      if (!SD.exists(logPath)) { record.logIndex = i; break; }
    }
    if (record.logIndex == 0) return false;
    saveRecord();
  }
  snprintf(logPath, sizeof(logPath), "/VEGA_%04u.CSV", record.logIndex);
  logFile = SD.open(logPath, FILE_APPEND);
  if (!logFile) return false;
  if (logFile.size() == 0) logFile.println(CSV_HEADER);
  logFile.flush();
  Serial.printf("[SD] logging to %s\n", logPath);
  return true;
}

static bool loggerBegin(FlightData& d) {
  pinMode(SD_DETECT_PIN, INPUT);
  d.sdLogging = loggerOpen();
  lastMountTryMs = millis();
  return d.sdLogging;
}

// Retry a missing card only on the pad: SD.begin() blocks ~2 s without one.
static void loggerMaintain(FlightData& d) {
  if (d.sdLogging || d.state > STATE_ARMED || millis() - lastMountTryMs < SD_RETRY_MS) return;
  lastMountTryMs = millis();
  d.sdLogging = loggerOpen();
}

static void loggerWrite(FlightData& d, bool forceFlush, bool fastFlush) {
  if (!d.sdLogging) return;
  if (d.state == STATE_LANDED) {
    if (d.ms - lastLandedLogMs < LOG_LANDED_MS) return;
    lastLandedLogMs = d.ms;
  }
  size_t n = logFile.printf(
    "%lu,%lu,%s,%u,%.2f,%.2f,%.2f,%.2f,%.0f,%.2f,"
    "%d,%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.2f,%d,%.2f,"
    "%d,%d,%u,%u,%d,%d,%d,%d\n",
    (unsigned long)d.ms, (unsigned long)d.bootCount, resetReasonName(d.resetReason), d.state,
    d.aglM, d.maxAglM, d.baroVelMps, d.altM, d.pressurePa, d.baroTempC,
    d.baroValid, d.accelG, d.ax, d.ay, d.az, d.gx, d.gy, d.gz, d.imuTempC, d.imuValid, d.vbat,
    d.cont1, d.cont2, d.attempts1, d.attempts2, d.gate1, d.gate2, d.loraOk, d.pulleyMode);
  if (n == 0) {
    logFile.close();
    d.sdLogging = false;
    Serial.println("[SD] write failed, logging stopped");
    return;
  }
  bool armedOrFlying = d.state >= STATE_ARMED && d.state <= STATE_DESCENT;
  uint32_t every = fastFlush ? LOG_FLUSH_PYRO_MS : armedOrFlying ? LOG_FLUSH_FLIGHT_MS : LOG_FLUSH_MS;
  if (forceFlush || d.ms - lastFlushMs >= every) {
    logFile.flush();
    lastFlushMs = d.ms;
  }
}
