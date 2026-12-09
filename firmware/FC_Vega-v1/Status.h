// =============================================================================
// VEGA v1.3 Flight Computer: Status.h
// 3 x WS2812B (driven by the ESP32 RMT peripheral, no library) and the buzzer.
//
//   LED1  sensors      green = BMP180 + MPU6050 OK, yellow = one, red = none
//   LED2  SD / LoRa    green = both OK,             yellow = one, red = none
//   LED3  flight state white = PAD_IDLE (measuring ground), red = ARMED (pyro live),
//                      blue = BOOST / COAST, orange = DESCENT, green = LANDED,
//                      magenta = ARMED in pulley test mode
//
//   Buzzer on the pad in flight mode, one pitch, two patterns (the serial line
//   names the failed check):
//     READY  one short chirp every 3 s: ARMED, BMP180 + MPU6050 + SD + LoRa OK,
//            CH1 and CH2 continuity, battery >= VBAT_LOW_V
//     ALARM  three fast beeps every 1.5 s: any of the above is missing
//   Silent in flight. After landing: a chirp every 2 s to help find the rocket.
//
//   Pulley test mode replaces both pad sounds with "Jingle Bells", looped without
//   a break while it waits for a pull (it stops at liftoff and starts again when
//   it re-arms). Flight mode never plays it, so the melody alone tells
//   anyone near the board that it is in pulley mode (the serial line still says
//   READY or ALARM).
// =============================================================================
#pragma once
#include <Arduino.h>
#include "Config.h"
#include "FlightData.h"

static bool ledReady = false;

static void ledsBegin() {
  ledReady = rmtInit(LED_PIN, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000);   // 100 ns ticks
}

// colors: 0xRRGGBB, scaled by LED_BRIGHTNESS. WS2812B wants G, R, B order.
static void ledsShow(const uint32_t colors[3]) {
  if (!ledReady) return;
  rmt_data_t bits[72];
  int k = 0;
  for (int led = 0; led < 3; led++) {
    uint8_t r = ((colors[led] >> 16) & 0xFF) * LED_BRIGHTNESS / 255;
    uint8_t g = ((colors[led] >> 8) & 0xFF) * LED_BRIGHTNESS / 255;
    uint8_t b = (colors[led] & 0xFF) * LED_BRIGHTNESS / 255;
    uint32_t grb = ((uint32_t)g << 16) | ((uint32_t)r << 8) | b;
    for (int i = 23; i >= 0; i--) {
      bool one = (grb >> i) & 1;
      bits[k].level0 = 1;
      bits[k].duration0 = one ? 8 : 4;    // 0.8 / 0.4 us high
      bits[k].level1 = 0;
      bits[k].duration1 = one ? 4 : 8;    // 0.4 / 0.8 us low
      k++;
    }
  }
  rmtWrite(LED_PIN, bits, 72, RMT_WAIT_FOR_EVER);
}

static uint32_t levelColor(int ok, int total) {
  if (ok == total) return 0x00FF00;
  return ok > 0 ? 0xFFA000 : 0xFF0000;
}

static uint32_t stateColor(uint8_t s) {
  switch (s) {
    case STATE_PAD_IDLE: return 0xFFFFFF;
    case STATE_ARMED:    return 0xFF0000;
    case STATE_BOOST:
    case STATE_COAST:    return 0x0000FF;
    case STATE_APOGEE:
    case STATE_DESCENT:  return 0xFF6000;
    case STATE_LANDED:   return 0x00FF00;
    default:             return 0x000000;
  }
}

static float vbatFilt = NAN;   // smoothed so a beep or TX dip does not trip the alarm

// nullptr = ready for flight, otherwise the first check that fails.
static const char* padCheck(const FlightData& d, bool baroPresent, bool imuPresent) {
  if (!baroPresent || !d.baroValid) return "BMP180";
  if (!imuPresent || !d.imuValid)   return "MPU6050";
  if (!d.sdLogging)                 return "SD";
  if (!d.loraOk)                    return "LoRa";
  if (!d.cont1)                     return "CH1 continuity";
  if (!d.cont2)                     return "CH2 continuity";
  if (!(vbatFilt >= VBAT_LOW_V))    return "low battery";
  if (d.state != STATE_ARMED)       return "not armed";
  return nullptr;
}

static void statusBegin() {
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  ledsBegin();
}

// "Jingle Bells" (J. Pierpont, 1857, public domain): the whole chorus, so it
// ends on the home note (C) instead of stopping halfway. Two octaves up (C7-G7)
// so it sits near the MLT-8530 resonance and stays loud.
// Durations in eighth notes: 1 = eighth, 2 = quarter, 3 = dotted quarter,
// 4 = half, 8 = whole.
enum : uint16_t { N_C7 = 2093, N_D7 = 2349, N_E7 = 2637, N_F7 = 2794, N_G7 = 3136 };
struct Note { uint16_t hz; uint8_t eighths; };
static const Note JINGLE[] = {
  // Jin-gle bells, jin-gle bells, jin-gle all the way,
  {N_E7, 2}, {N_E7, 2}, {N_E7, 4}, {N_E7, 2}, {N_E7, 2}, {N_E7, 4},
  {N_E7, 2}, {N_G7, 2}, {N_C7, 3}, {N_D7, 1}, {N_E7, 8},
  // oh what fun it is to ride in a one-horse o-pen sleigh, hey!
  {N_F7, 2}, {N_F7, 2}, {N_F7, 3}, {N_F7, 1}, {N_F7, 2}, {N_E7, 2}, {N_E7, 2}, {N_E7, 1}, {N_E7, 1},
  {N_E7, 2}, {N_D7, 2}, {N_D7, 2}, {N_E7, 2}, {N_D7, 4}, {N_G7, 4},
  // Jin-gle bells, jin-gle bells, jin-gle all the way,
  {N_E7, 2}, {N_E7, 2}, {N_E7, 4}, {N_E7, 2}, {N_E7, 2}, {N_E7, 4},
  {N_E7, 2}, {N_G7, 2}, {N_C7, 3}, {N_D7, 1}, {N_E7, 8},
  // oh what fun it is to ride in a one-horse o-pen sleigh.
  {N_F7, 2}, {N_F7, 2}, {N_F7, 2}, {N_F7, 2}, {N_F7, 2}, {N_E7, 2}, {N_E7, 2}, {N_E7, 1}, {N_E7, 1},
  {N_G7, 2}, {N_G7, 2}, {N_F7, 2}, {N_D7, 2}, {N_C7, 8}};
static const uint8_t  JINGLE_LEN = sizeof(JINGLE) / sizeof(JINGLE[0]);
static const uint16_t JINGLE_EIGHTH_MS = 110;            // quarter = 220 ms, a lively sleigh-ride tempo
static const uint16_t JINGLE_GAP_MS = 30;                // silence that separates repeated notes
static uint8_t  jingleNext = JINGLE_LEN;                 // == JINGLE_LEN: not playing
static uint32_t jingleNextMs = 0;

static void jingleStart(uint32_t now) { jingleNext = 0; jingleNextMs = now; }
static void jingleStop() { jingleNext = JINGLE_LEN; }

// Non-blocking: starts the next note when the previous one's slot is over.
// True while playing.
static bool jingleUpdate(uint32_t now) {
  if (jingleNext >= JINGLE_LEN) {
    if ((int32_t)(now - jingleNextMs) < 0) return true; // let the last note ring out
    return false;
  }
  if ((int32_t)(now - jingleNextMs) >= 0) {
    const Note& n = JINGLE[jingleNext++];
    uint16_t slot = n.eighths * JINGLE_EIGHTH_MS;
    tone(BUZZER_PIN, n.hz, slot - JINGLE_GAP_MS);
    jingleNextMs = now + slot;
  }
  return true;
}

static void statusUpdate(const FlightData& d, bool baroPresent, bool imuPresent) {
  static uint32_t lastLedMs = 0, cycleStartMs = 0;
  static bool wasPulleyArmed = false;
  static uint8_t beepsLeft = 0;
  static uint16_t beepLen = 0;
  static uint32_t nextBeepMs = 0;
  uint32_t now = millis();

  if (now - lastLedMs >= 250) {
    lastLedMs = now;
    if (!isnan(d.vbat)) vbatFilt = isnan(vbatFilt) ? d.vbat : vbatFilt * 0.9f + d.vbat * 0.1f;
    uint32_t c[3] = {
      levelColor((baroPresent && d.baroValid) + (imuPresent && d.imuValid), 2),
      levelColor(d.sdLogging + d.loraOk, 2),
      d.pulleyMode && d.state == STATE_ARMED ? 0xFF00FFu : stateColor(d.state)};
    ledsShow(c);
  }

  // Buzzer. tone() with a duration is non-blocking.
  bool pad = d.state <= STATE_ARMED;
  bool landed = d.state == STATE_LANDED;

  // Pulley test mode on the pad: the melody instead of READY / ALARM.
  bool pulleyArmed = d.pulleyMode && d.state == STATE_ARMED;
  if (pulleyArmed && !wasPulleyArmed) jingleStart(now);  // mode switched on, or re-armed
  wasPulleyArmed = pulleyArmed;
  if (d.pulleyMode && pad) {
    if (jingleUpdate(now)) { cycleStartMs = now; return; }
    if (now - cycleStartMs >= PULLEY_JINGLE_REST_MS) jingleStart(now);   // loop it
    return;
  }
  jingleStop();                                          // a pull, or back to flight mode

  if (!pad && !landed) { beepsLeft = 0; return; }
  if (landed) {
    if (now - cycleStartMs >= 2000) { cycleStartMs = now; tone(BUZZER_PIN, BUZZER_FREQ_HZ, 200); }
    return;
  }

  // Flight mode on the pad, one pitch only (never a melody):
  //   READY  one short chirp every 3 s (a calm heartbeat)
  //   ALARM  three fast beeps every 1.5 s
  bool ready = padCheck(d, baroPresent, imuPresent) == nullptr;
  if (now - cycleStartMs >= (ready ? READY_EVERY_MS : ALARM_EVERY_MS)) {
    cycleStartMs = now;
    beepsLeft = ready ? 1 : 3;
    beepLen = ready ? 80 : 100;
    nextBeepMs = now;
  }
  if (beepsLeft && (int32_t)(now - nextBeepMs) >= 0) {
    tone(BUZZER_PIN, BUZZER_FREQ_HZ, beepLen);
    beepsLeft--;
    nextBeepMs = now + 2 * beepLen;                      // equal on and off time
  }
}
