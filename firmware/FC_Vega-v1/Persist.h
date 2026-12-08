// =============================================================================
// VEGA v1.3 Flight Computer: Persist.h
// Flight record that survives a reset, so an in-flight reboot continues the
// flight instead of starting over (the LASC failure: after the pyro fired the
// FC rebooted, re-measured "ground" in the air and opened a new log file).
//
// Two copies: RTC memory (instant, survives software/watchdog resets) and NVS
// flash (survives a brownout that wipes RTC memory). Each has a sequence
// number and a checksum; boot uses the newest valid one.
//
// The record is cleared only on a power-on reset, which is what pulling and
// re-inserting the RBF does (and the EN button, and opening the serial port on
// the DevKit). Any other reset reason means "we may be flying".
// =============================================================================
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <esp_system.h>
#include <esp_attr.h>
#include "FlightData.h"

struct FlightRecord {
  uint32_t magic;
  uint32_t seq;
  uint8_t  state;          // FlightState at the last save
  uint8_t  attempts[2];    // pyro attempts already made per channel
  uint16_t logIndex;       // /VEGA_<n>.CSV, reopened in append mode on resume
  float    groundPa;       // 0 = not measured yet
  float    gyroBias[3];
  uint32_t checksum;
};

static const uint32_t RECORD_MAGIC = 0x56454741;   // "VEGA"
RTC_NOINIT_ATTR static FlightRecord rtcRecord;
static FlightRecord record;
static Preferences prefs;

static uint32_t recordChecksum(const FlightRecord& r) {
  const uint8_t* p = (const uint8_t*)&r;
  uint32_t h = 2166136261u;                          // FNV-1a
  for (size_t i = 0; i < offsetof(FlightRecord, checksum); i++) h = (h ^ p[i]) * 16777619u;
  return h;
}

static bool recordValid(const FlightRecord& r) {
  return r.magic == RECORD_MAGIC && r.checksum == recordChecksum(r);
}

// RTC first (microseconds), then flash (a few ms). Call on events only.
static void saveRecord() {
  record.magic = RECORD_MAGIC;
  record.seq++;
  record.checksum = recordChecksum(record);
  rtcRecord = record;
  prefs.putBytes("rec", &record, sizeof(record));
}

// Fast copy only, for the instant a pyro gate turns on (flash write follows).
static void saveRecordRtcOnly() {
  record.magic = RECORD_MAGIC;
  record.seq++;
  record.checksum = recordChecksum(record);
  rtcRecord = record;
}

// Loads the record and returns true if this boot should continue a flight
// (the record is valid and the reset was not a power-on).
static bool loadRecord(uint8_t resetReason, uint32_t& bootCount) {
  prefs.begin("vega", false);
  bootCount = prefs.getUInt("boots", 0) + 1;
  prefs.putUInt("boots", bootCount);

  FlightRecord nvs{};
  bool nvsOk = prefs.getBytes("rec", &nvs, sizeof(nvs)) == sizeof(nvs) && recordValid(nvs);
  bool rtcOk = recordValid(rtcRecord);

  if (resetReason == ESP_RST_POWERON || (!nvsOk && !rtcOk)) {
    // Overwrite the old flight's record now: if this boot crashes before the
    // next save, the following reset must not resume a flight from another day.
    memset(&record, 0, sizeof(record));
    saveRecord();
    return false;
  }
  if (rtcOk && (!nvsOk || rtcRecord.seq >= nvs.seq)) record = rtcRecord;
  else record = nvs;
  return true;
}

static const char* resetReasonName(uint8_t r) {
  switch (r) {
    case ESP_RST_POWERON:   return "POWERON";
    case ESP_RST_EXT:       return "EXT";
    case ESP_RST_SW:        return "SW";
    case ESP_RST_PANIC:     return "PANIC";
    case ESP_RST_INT_WDT:   return "INT_WDT";
    case ESP_RST_TASK_WDT:  return "TASK_WDT";
    case ESP_RST_WDT:       return "WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT:  return "BROWNOUT";
    case ESP_RST_SDIO:      return "SDIO";
    default:                return "UNKNOWN";
  }
}
