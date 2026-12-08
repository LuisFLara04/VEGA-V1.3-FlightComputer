// =============================================================================
// VEGA v1.3 Flight Computer: Telemetry.h
// RFM95W downlink to the MAGNIS ground station (PROFILE_ROCKET):
// 915 MHz, SF9, BW 125 kHz, CR 4/5, sync word 0x12, CRC on, preamble 8.
// Payload: the 98-byte IGNIS TelemetryPacket, sent raw (MAGNIS accepts it with
// or without the 4-byte RadioHead header). Vega has no SHT40 or GPS, so those
// fields go out as NaN / 0 and MAGNIS shows no fix.
//
// Time on air for 98 bytes at SF9 is ~533 ms, so the flight rate is one packet
// every 600 ms. TX power: 20 dBm from liftoff to landing, 17 dBm otherwise
// (see Config.h for the datasheet duty-cycle limit). Sending is non-blocking: if the radio is still transmitting,
// this cycle is skipped. Telemetry never stops, including after landing.
//
// Library: "LoRa" by Sandeep Mistry (0.8.0). SD and LoRa share the SPI bus;
// both use SPI transactions from the same loop, so no extra locking is needed.
// =============================================================================
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <LoRa.h>
#include "Config.h"
#include "FlightData.h"

struct __attribute__((packed)) TelemetryPacket {   // MUST match MAGNIS_GS_v1.ino
  uint32_t seq;
  uint32_t timestamp_ms;
  uint8_t  state;
  float    pressure_pa;
  float    baro_alt_m;
  float    agl_m;
  float    baro_temp_c;
  uint8_t  baro_valid;
  float    sht_temp_c;
  float    humidity_pct;
  float    accel_x_g;
  float    accel_y_g;
  float    accel_z_g;
  float    accel_total_g;
  float    gyro_x_dps;
  float    gyro_y_dps;
  float    gyro_z_dps;
  float    mpu_temp_c;
  uint8_t  imu_valid;
  double   gps_lat;
  double   gps_lon;
  float    gps_alt_m;
  uint8_t  gps_sats;
  uint8_t  gps_fix;
  float    battery_v;
  uint8_t  pyro1_continuity;
  uint8_t  pyro2_continuity;
  uint8_t  pyro1_fired;
  uint8_t  pyro2_fired;
  uint8_t  sd_logging;
};
static_assert(sizeof(TelemetryPacket) == 98, "TelemetryPacket must stay 98 bytes (MAGNIS)");

static uint32_t tlmSeq = 0;
static uint32_t tlmBusySinceMs = 0;
static int      tlmPowerDbm = LORA_TX_POWER_DBM;

static bool telemetryBegin(FlightData& d) {
  LoRa.setPins(LORA_CS_PIN, LORA_RST_PIN, LORA_DIO0_PIN);
  LoRa.setSPI(SPI);
  LoRa.setSPIFrequency(LORA_SPI_HZ);
  d.loraOk = LoRa.begin(LORA_FREQ_HZ);   // also pulses RESET
  if (!d.loraOk) return false;
  LoRa.setSpreadingFactor(LORA_SF);
  LoRa.setSignalBandwidth(LORA_BW_HZ);
  LoRa.setCodingRate4(LORA_CR_DENOM);
  LoRa.setSyncWord(LORA_SYNC_WORD);
  LoRa.setPreambleLength(LORA_PREAMBLE);
  LoRa.setTxPower(LORA_TX_POWER_DBM, PA_OUTPUT_PA_BOOST_PIN);
  LoRa.enableCrc();
  LoRa.idle();
  return true;
}

static void telemetrySend(const FlightData& d) {
  if (!d.loraOk) return;

  // beginPacket() returns 0 while the previous packet is still on air.
  if (!LoRa.beginPacket()) {
    if (tlmBusySinceMs == 0) tlmBusySinceMs = millis();
    if (millis() - tlmBusySinceMs > LORA_TX_STUCK_MS) {   // TxDone never came
      LoRa.idle();
      tlmBusySinceMs = 0;
      Serial.println("[LORA] TX stuck, radio set to idle");
    }
    return;
  }
  tlmBusySinceMs = 0;

  // beginPacket() left the radio in standby, so the PA can be changed now.
  bool flying = d.state >= STATE_BOOST && d.state <= STATE_DESCENT;
  int power = flying ? LORA_TX_POWER_FLIGHT_DBM : LORA_TX_POWER_DBM;
  if (power != tlmPowerDbm) {
    LoRa.setTxPower(power, PA_OUTPUT_PA_BOOST_PIN);
    tlmPowerDbm = power;
    Serial.printf("[LORA] TX power %d dBm\n", power);
  }

  TelemetryPacket p{};
  p.seq = tlmSeq++;
  p.timestamp_ms = d.ms;
  p.state = d.state;
  p.pressure_pa = d.pressurePa;
  p.baro_alt_m = d.altM;
  p.agl_m = d.aglM;
  p.baro_temp_c = d.baroTempC;
  p.baro_valid = d.baroValid;
  p.sht_temp_c = NAN;
  p.humidity_pct = NAN;
  p.accel_x_g = d.ax;
  p.accel_y_g = d.ay;
  p.accel_z_g = d.az;
  p.accel_total_g = d.accelG;
  p.gyro_x_dps = d.gx;
  p.gyro_y_dps = d.gy;
  p.gyro_z_dps = d.gz;
  p.mpu_temp_c = d.imuTempC;
  p.imu_valid = d.imuValid;
  p.battery_v = d.vbat;
  p.pyro1_continuity = d.cont1;
  p.pyro2_continuity = d.cont2;
  p.pyro1_fired = d.attempts1 > 0;
  p.pyro2_fired = d.attempts2 > 0;
  p.sd_logging = d.sdLogging;

  LoRa.write((const uint8_t*)&p, sizeof(p));
  LoRa.endPacket(true);   // async: returns now, the radio finishes on its own
}
