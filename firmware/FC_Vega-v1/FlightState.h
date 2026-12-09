// =============================================================================
// VEGA v1.3 Flight Computer: FlightState.h
// PAD_IDLE -> ARMED -> BOOST -> COAST -> APOGEE -> DESCENT -> LANDED
// Thresholds and the reasons behind them come from IGNIS heavy_13 flight data
// (see Config.h). Barometric + acceleration thresholds, no Kalman filter.
//
// Interlocks:
//   - Liftoff needs >= 1.8 g for 250 ms, or a barometric climb of >= 15 m/s
//     for 150 ms (works with a dead IMU). Pulley test mode: 20 ms and 1.5 m.
//   - Deployment only after BOOST -> COAST, at apogee (4 falling samples) or
//     on the apogee timeout, and only if the peak AGL reached MIN_APOGEE_AGL_M.
//     A lower peak means a false liftoff (pad jerk, barometer glitch): back to
//     ARMED without firing, so the real launch is still detected.
//   - After a reboot in descent, firing is permitted only while still
//     airborne: valid barometer and AGL >= MIN_APOGEE_AGL_M.
//   - LANDED locks the pyro channels out for good.
// =============================================================================
#pragma once
#include <Arduino.h>
#include "Config.h"
#include "FlightData.h"
#include "Pyro.h"
#include "Persist.h"
#include "Sensors.h"

static float    groundPa = 0;
static bool     groundReady = false;
static double   groundSum = 0;
static uint16_t groundN = 0;

static uint32_t stateSinceMs = 0;
static uint32_t boostAboveSinceMs = 0;  static bool boostAbove = false;
static uint32_t climbSinceMs = 0;       static bool climbing = false;
static float    velBaseAlt = 0;         static uint32_t velBaseMs = 0;  static bool velHaveBase = false;

static float    fallSamples[APOGEE_FALLING_SAMPLES];
static uint8_t  fallCount = 0;
static uint32_t lastFallSampleMs = 0;
static double   fallSum = 0;            static uint16_t fallN = 0;   // averaged between samples

static float    landedRefAlt = NAN;     static uint32_t landedSinceMs = 0;
static bool     resumedDescent = false;

// Flight values, or the pulley test values while d.pulleyMode is on.
static float minApogeeAgl(const FlightData& d) {
  return d.pulleyMode ? PULLEY_MIN_APOGEE_AGL_M : MIN_APOGEE_AGL_M;
}
static uint32_t boostDebounceMs(const FlightData& d) {
  return d.pulleyMode ? PULLEY_BOOST_DEBOUNCE_MS : BOOST_DEBOUNCE_MS;
}

// USB serial commands, accepted only on the pad: "pulley" and "flight".
static void handleSerialCommands(FlightData& d) {
  static char line[16];
  static uint8_t len = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') {
      if (len < sizeof(line) - 1) line[len++] = tolower(c);
      continue;
    }
    if (len == 0) continue;
    line[len] = 0;
    len = 0;
    bool onPad = d.state <= STATE_ARMED && !d.resumed;
    if (strcmp(line, "pulley") == 0 || strcmp(line, "flight") == 0) {
      if (!onPad) { Serial.println("[CMD] refused: only on the pad"); continue; }
      d.pulleyMode = strcmp(line, "pulley") == 0;
      record.pulley = d.pulleyMode;     // survives a brownout (e-match dip), not a power-on
      saveRecord();
      Serial.printf("[CMD] %s: liftoff %lu ms, deploy only above %.1f m%s\n",
                    d.pulleyMode ? "PULLEY TEST MODE ON" : "flight mode",
                    (unsigned long)boostDebounceMs(d), minApogeeAgl(d),
                    d.pulleyMode ? ". NOT FOR FLIGHT: type flight or reset to leave." : "");
    } else {
      Serial.printf("[CMD] unknown '%s' (use: pulley, flight)\n", line);
    }
  }
}

static void setState(FlightData& d, FlightState s) {
  Serial.printf("[FSM] %s -> %s at %lu ms (AGL %.1f m)\n", stateName(d.state), stateName(s),
                (unsigned long)d.ms, d.aglM);
  d.state = s;
  stateSinceMs = d.ms;
  record.state = s;
  saveRecord();
}

// Called from setup() when the record says we were flying.
static void flightResume(FlightData& d) {
  groundPa = record.groundPa;
  groundReady = groundPa > 0;
  stateSinceMs = millis();
  uint8_t s = record.state;
  if (s == STATE_BOOST || s == STATE_COAST) {
    d.state = STATE_COAST;              // apogee detection runs as normal
  } else if (s == STATE_APOGEE || s == STATE_DESCENT) {
    d.state = STATE_DESCENT;
    resumedDescent = true;              // pyro sequence restarts in flightUpdate()
  } else if (s == STATE_LANDED) {
    d.state = STATE_LANDED;
    pyroLockout();
  } else {
    d.state = STATE_PAD_IDLE;           // reset on the pad: measure ground again
    groundReady = false;
  }
  d.resumed = d.state != STATE_PAD_IDLE;   // a pad reset starts a normal flight
  d.pulleyMode = record.pulley != 0;        // pulley test interrupted by a brownout
  if (!groundReady && d.state != STATE_PAD_IDLE) pyroLockout();   // no reference: never fire
  Serial.printf("[FSM] RESUME from %s as %s, ground %.0f Pa, attempts %u/%u\n", stateName(s),
                stateName(d.state), groundPa, record.attempts[0], record.attempts[1]);
}

// Power-on reset with an in-flight record: are we still in the air? Reads the
// barometer for RESUME_SETTLE_MS + RESUME_CHECK_MS (blocking, from setup()),
// ignores the settle part, and fits a straight
// line to the altitude above that flight's ground. Needs height AND motion.
static bool stillFlying(FlightData& d, float flightGroundPa) {
  double st = 0, sa = 0, stt = 0, sta = 0;
  int n = 0;
  uint32_t t0 = millis(), last = 0;
  while (millis() - t0 < RESUME_SETTLE_MS + RESUME_CHECK_MS) {
    if (millis() - last < TICK_MS) { delay(1); continue; }
    last = millis();
    d.ms = last;
    // Fresh temperature every sample: right after power-on the BMP180 warms up and
    // a 1 s old temperature makes the pressure drift ~20 Pa/s (looks like ~1.8 m/s).
    bmpHaveTemp = false;
    readSensors(d);
    if (!d.baroValid || last - t0 < RESUME_SETTLE_MS) continue;
    double t = (last - t0) / 1000.0;
    double agl = altitudeFromPressure(d.pressurePa, flightGroundPa);
    st += t; sa += agl; stt += t * t; sta += t * agl; n++;
  }
  if (n < 20) {
    Serial.printf("[FSM] power-on check: only %d barometer samples, not resuming\n", n);
    return false;
  }
  double den = n * stt - st * st;
  float vel = den > 0 ? (n * sta - st * sa) / den : 0;
  float agl = sa / n;
  bool flying = agl >= MIN_APOGEE_AGL_M && fabsf(vel) >= RESUME_MIN_SPEED_MPS;
  Serial.printf("[FSM] power-on check: AGL %.1f m, %.1f m/s -> %s\n", agl, vel,
                flying ? "STILL FLYING, resuming" : "on the ground, new flight");
  return flying;
}

static void updateBaroVelocity(FlightData& d) {
  if (!d.baroValid) return;
  if (!velHaveBase) { velBaseAlt = d.altM; velBaseMs = d.ms; velHaveBase = true; return; }
  uint32_t dt = d.ms - velBaseMs;
  if (dt >= BARO_VEL_WINDOW_MS) {
    d.baroVelMps = (d.altM - velBaseAlt) * 1000.0f / dt;
    velBaseAlt = d.altM;
    velBaseMs = d.ms;
  }
}

// True when the last APOGEE_FALLING_SAMPLES averaged altitudes strictly fall.
static bool apogeeDetected(FlightData& d) {
  if (d.baroValid) { fallSum += d.aglM; fallN++; }
  if (d.ms - lastFallSampleMs < APOGEE_SAMPLE_MS || fallN == 0) return false;
  lastFallSampleMs = d.ms;
  float avg = fallSum / fallN;
  fallSum = 0; fallN = 0;
  for (int i = APOGEE_FALLING_SAMPLES - 1; i > 0; i--) fallSamples[i] = fallSamples[i - 1];
  fallSamples[0] = avg;                                    // [0] = newest
  if (fallCount < APOGEE_FALLING_SAMPLES) { fallCount++; return false; }
  for (int i = 0; i < APOGEE_FALLING_SAMPLES - 1; i++)
    if (fallSamples[i] >= fallSamples[i + 1]) return false;
  return true;
}

// Back to ARMED, waiting for a new liftoff: after a false liftoff, or in pulley
// test mode after landing. Pyro stays as it is (pyroRearm() is separate).
static void backToArmed(FlightData& d, const char* why) {
  d.maxAglM = 0;
  fallCount = 0;
  fallSum = 0;
  fallN = 0;
  boostAbove = false;
  climbing = false;
  landedRefAlt = NAN;
  resumedDescent = false;
  Serial.printf("[FSM] back to ARMED: %s\n", why);
  setState(d, STATE_ARMED);
}

static void startDeployment(FlightData& d, const char* why) {
  // Peak below the deploy altitude: this was not a flight (a jerk or a barometer
  // glitch on the pad). Never fire, and do not lock out either: otherwise the
  // real launch would find the FC already LANDED and nothing would deploy.
  if (d.maxAglM < minApogeeAgl(d) && groundReady) {
    Serial.printf("[FSM] APOGEE (%s), peak %.1f m < %.1f m: not a flight\n", why, d.maxAglM,
                  minApogeeAgl(d));
    backToArmed(d, "false liftoff");
    return;
  }
  setState(d, STATE_APOGEE);
  if (d.maxAglM >= minApogeeAgl(d)) {
    Serial.printf("[FSM] APOGEE (%s), peak %.1f m: deploying\n", why, d.maxAglM);
    pyroStart(d.ms, d);
  } else {
    Serial.printf("[FSM] APOGEE (%s), peak %.1f m < %.1f m: NO deployment\n", why, d.maxAglM,
                  minApogeeAgl(d));
    pyroLockout();
  }
  setState(d, STATE_DESCENT);
}

// Call every tick after readSensors(). Returns whether pyro may fire this tick.
static bool flightUpdate(FlightData& d) {
  if (groundReady && d.baroValid) d.aglM = altitudeFromPressure(d.pressurePa, groundPa);
  updateBaroVelocity(d);
  if (d.state >= STATE_BOOST && d.baroValid && d.aglM > d.maxAglM) d.maxAglM = d.aglM;

  switch (d.state) {
    case STATE_PAD_IDLE:
      // Skip the warm-up: the first second after boot read ~1.5 m low on the bench.
      if (d.baroValid && d.ms >= GROUND_SETTLE_MS) { groundSum += d.pressurePa; groundN++; }
      if (groundN >= GROUND_CAL_SAMPLES) {
        groundPa = groundSum / groundN;
        groundReady = true;
        record.groundPa = groundPa;
        setState(d, STATE_ARMED);
      }
      break;

    case STATE_ARMED: {
      // Follow slow weather drift; the 250 ms liftoff debounce barely moves it.
      if (d.baroValid) groundPa += GROUND_TRACK_ALPHA * (d.pressurePa - groundPa);

      bool accelHigh = d.imuValid && d.accelG >= BOOST_ACCEL_G;
      if (accelHigh && !boostAbove) { boostAbove = true; boostAboveSinceMs = d.ms; }
      if (!accelHigh) boostAbove = false;

      bool climb = d.baroValid && d.baroVelMps >= BOOST_BARO_CLIMB_MPS;
      if (climb && !climbing) { climbing = true; climbSinceMs = d.ms; }
      if (!climb) climbing = false;

      if ((boostAbove && d.ms - boostAboveSinceMs >= boostDebounceMs(d)) ||
          (climbing && d.ms - climbSinceMs >= BOOST_BARO_SUSTAIN_MS)) {
        record.groundPa = groundPa;
        d.maxAglM = d.aglM;
        setState(d, STATE_BOOST);
      }
      break;
    }

    case STATE_BOOST:
      if ((d.imuValid && d.accelG <= BURNOUT_ACCEL_G) || d.ms - stateSinceMs >= BURNOUT_TIMEOUT_MS) {
        fallCount = 0;
        setState(d, STATE_COAST);
      }
      break;

    case STATE_COAST:
      if (apogeeDetected(d)) startDeployment(d, "baro");
      else if (d.ms - stateSinceMs >= APOGEE_TIMEOUT_MS) startDeployment(d, "timeout");
      break;

    case STATE_APOGEE:                 // transient, normally passed in one tick
      setState(d, STATE_DESCENT);
      break;

    case STATE_DESCENT:
      if (resumedDescent) {            // reboot under the parachute
        resumedDescent = false;
        pyroStart(d.ms, d);
      }
      // Landed: absolute altitude steady within 2 m for 5 s (needs no ground reference).
      if (d.baroValid) {
        if (isnan(landedRefAlt) || fabsf(d.altM - landedRefAlt) > LANDED_ALT_DELTA_M) {
          landedRefAlt = d.altM;
          landedSinceMs = d.ms;
        } else if (d.ms - landedSinceMs >= LANDED_STABLE_MS && !pyroActive) {
          pyroLockout();
          setState(d, STATE_LANDED);
        }
      }
      break;

    case STATE_LANDED:
      // Pulley test mode only: back to ARMED for the next pull, in the same log file.
      if (d.pulleyMode) {
        pyroRearm();
        backToArmed(d, "pulley test, ready for the next pull");
      }
      break;
  }

  bool airborne = d.baroValid && groundReady && d.aglM >= minApogeeAgl(d);
  bool normalDeploy = !d.resumed && d.maxAglM >= minApogeeAgl(d);
  return d.state == STATE_DESCENT && (normalDeploy || airborne);
}
