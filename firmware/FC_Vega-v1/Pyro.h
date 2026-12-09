// =============================================================================
// VEGA v1.3 Flight Computer: Pyro.h
// Single deployment at apogee with a backup charge, same scheme as IGNIS v5:
//   t = 0      CH1 (primary) fires for PYRO_PULSE_MS.
//   t = pulse  CH2 (backup, same parachute) fires as CH1 ends. Always.
//   Retry      if a channel still reads continuity after its pulse, the
//              e-match did not burn open: fire it again, PYRO_RETRY_GAP_MS
//              after its pulse ended, up to PYRO_MAX_ATTEMPTS per channel.
// Rules:
//   - Never both gates on at once (no doubled pyro current).
//   - Nothing fires until the flight logic starts a sequence (apogee, or a
//     reboot during descent) and permits it on this tick.
//   - No new attempt after PYRO_WINDOW_MS from the start of the sequence.
//   - Continuity never blocks the first attempt; it only decides retries.
//   - The non-blocking pulse keeps logging and telemetry running while firing
//     (the LASC code blocked for 1 s inside delay()).
//
// HARDWARE: the gate optocouplers (U1, U3) have no series resistor, so the
// GPIO drive strength is lowered to limit the LED current. Bench-check that
// the MOSFET still switches fully on the flight battery.
// =============================================================================
#pragma once
#include <Arduino.h>
#include <driver/gpio.h>
#include "Config.h"
#include "FlightData.h"
#include "Persist.h"

static const uint8_t PYRO_GATE[2] = {PYRO1_GATE_PIN, PYRO2_GATE_PIN};

static bool     pyroActive = false;       // a sequence is running
static bool     pyroLocked = false;       // landed / recovery: never fire again
static uint32_t pyroStartMs = 0;
static bool     pyroOn[2] = {false, false};
static uint32_t pyroOnMs[2] = {0, 0};
static uint32_t pyroEndMs[2] = {0, 0};
static bool     pyroHadCont[2] = {false, false};   // continuity before the first pulse

// First thing in setup(): both gates LOW.
static void pyroInitSafe() {
  for (int ch = 0; ch < 2; ch++) {
    digitalWrite(PYRO_GATE[ch], LOW);
    pinMode(PYRO_GATE[ch], OUTPUT);
    digitalWrite(PYRO_GATE[ch], LOW);
    gpio_set_drive_capability((gpio_num_t)PYRO_GATE[ch], GPIO_DRIVE_CAP_1);
  }
}

static void pyroAllOff() {
  for (int ch = 0; ch < 2; ch++) {
    digitalWrite(PYRO_GATE[ch], LOW);
    pyroOn[ch] = false;
  }
}

static void pyroLockout() {
  pyroAllOff();
  pyroLocked = true;
  pyroActive = false;
}

// Pulley test mode only (FlightState.h, after LANDED): unlock the channels and
// clear the attempt counts so the next pull is a full new attempt.
static void pyroRearm() {
  pyroAllOff();
  pyroLocked = false;
  pyroActive = false;
  for (int ch = 0; ch < 2; ch++) {
    pyroEndMs[ch] = 0;
    pyroHadCont[ch] = false;
    record.attempts[ch] = 0;
  }
}

// Start the sequence (apogee, or a reboot during descent). Attempt counts
// already made are in record.attempts and count against the limit.
static void pyroStart(uint32_t now, const FlightData& d) {
  if (pyroLocked || pyroActive) return;
  pyroActive = true;
  pyroStartMs = now;
  pyroHadCont[0] = d.cont1;
  pyroHadCont[1] = d.cont2;
}

static void pyroFire(int ch, uint32_t now) {
  record.attempts[ch]++;
  saveRecordRtcOnly();                  // counted before the gate turns on
  digitalWrite(PYRO_GATE[ch], HIGH);
  pyroOn[ch] = true;
  pyroOnMs[ch] = now;
  Serial.printf("[PYRO] CH%d attempt %u\n", ch + 1, record.attempts[ch]);
  saveRecord();                         // flash copy, after the gate is on
}

// Call every tick. firePermitted comes from the flight logic.
static void pyroUpdate(uint32_t now, FlightData& d, bool firePermitted) {
  // End a running pulse first. Only one gate is ever on.
  for (int ch = 0; ch < 2; ch++) {
    if (pyroOn[ch] && now - pyroOnMs[ch] >= PYRO_PULSE_MS) {
      digitalWrite(PYRO_GATE[ch], LOW);
      pyroOn[ch] = false;
      pyroEndMs[ch] = now;
    }
  }

  bool busy = pyroOn[0] || pyroOn[1];
  if (pyroActive && !pyroLocked && !busy && firePermitted && now - pyroStartMs <= PYRO_WINDOW_MS) {
    const bool cont[2] = {d.cont1, d.cont2};
    for (int ch = 0; ch < 2; ch++) {
      uint8_t n = record.attempts[ch];
      if (n >= PYRO_MAX_ATTEMPTS) continue;
      // First attempt: always (CH1 first, CH2 when CH1's pulse has ended).
      // Retry: the e-match had continuity before, still has it, and the gap passed.
      // pyroEndMs == 0 with attempts made means the pulse was in a previous boot.
      bool first = (n == 0);
      bool retry = !first && pyroHadCont[ch] && cont[ch] &&
                   (pyroEndMs[ch] == 0 || now - pyroEndMs[ch] >= PYRO_RETRY_GAP_MS);
      if (first || retry) {
        pyroFire(ch, now);
        break;
      }
    }
  }
  if (pyroActive && !pyroOn[0] && !pyroOn[1] && now - pyroStartMs > PYRO_WINDOW_MS) {
    pyroActive = false;
  }

  d.attempts1 = record.attempts[0];
  d.attempts2 = record.attempts[1];
  d.gate1 = pyroOn[0];
  d.gate2 = pyroOn[1];
}

// Logging flushes faster while this is true.
static bool pyroWindowOpen(uint32_t now) {
  return pyroActive || (pyroEndMs[0] && now - pyroEndMs[0] < 4000) ||
         (pyroEndMs[1] && now - pyroEndMs[1] < 4000);
}
