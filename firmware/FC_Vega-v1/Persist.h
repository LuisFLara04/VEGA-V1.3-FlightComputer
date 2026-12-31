// =============================================================================
// VEGA v1.3 Flight Computer: Persist.h
// Flight record that survives a reset, so an in-flight reboot continues the
// flight instead of starting over (seen on an IGNIS test flight: after the pyro fired the
// FC rebooted, re-measured "ground" in the air and opened a new log file).
//
// Two copies: RTC memory (instant, survives software/watchdog resets) and NVS
// flash (survives a brownout that wipes RTC memory). Each has a sequence
// number and a checksum; boot uses the newest valid one.
//
// Any reset other than power-on means "we may be flying": the record is reused.
// A power-on reset is what pulling and re-inserting the RBF does (and the EN
// button, opening the serial port on the DevKit, or a battery contact that
// bounces). Then the record is cleared, but an in-flight record (BOOST to
// DESCENT) is kept aside as "cand" in flash. setup() resumes it only if the
// barometer shows the rocket is high above that flight's ground AND moving
// (stillFlying() in FlightState.h). On the pad neither is true, even when the
// weather has changed since the old flight, so a stale record never resumes.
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
  uint8_t  pulley;         // pulley test mode: kept through a brownout, cleared at power-on
  uint16_t logIndex;       // /VEGA_<n>.CSV, reopened in append mode on resume
  float    groundPa;       // 0 = not measured yet
  float    gyroBias[3];
  uint32_t checksum;
};

static const uint32_t RECORD_MAGIC = 0x56454732;   // "VEG2" (layout with the pulley flag)
RTC_NOINIT_ATTR static FlightRecord rtcRecord;
static FlightRecord record;
static Preferences prefs;
static FlightRecord powerLossRecord;     // in-flight record found at a power-on, not trusted yet
static bool havePowerLossRecord = false;

static bool recordInFlight(const FlightRecord& r) {
  return r.state >= STATE_BOOST && r.state <= STATE_DESCENT && r.groundPa > 0;
}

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
    // Power-on with an in-flight record: keep it aside for stillFlying(). It stays
    // in "cand" until a boot decides, so a contact that bounces several times
    // does not lose it.
    FlightRecord cand{};
    if (resetReason == ESP_RST_POWERON) {
      if (nvsOk && recordInFlight(nvs)) {
        cand = nvs;
        prefs.putBytes("cand", &cand, sizeof(cand));
      } else if (prefs.getBytes("cand", &cand, sizeof(cand)) != sizeof(cand)) {
        cand.magic = 0;
      }
    }
    havePowerLossRecord = recordValid(cand) && recordInFlight(cand);
    if (havePowerLossRecord) powerLossRecord = cand;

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

// After stillFlying() decided: continue the kept flight, or forget it for good.
static void resolvePowerLoss(bool resume) {
  if (resume) {
    record = powerLossRecord;
    record.pulley = 0;                  // a power-on always returns to the flight values
    saveRecord();
  }
  prefs.remove("cand");
  havePowerLossRecord = false;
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
