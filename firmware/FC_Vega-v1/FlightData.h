// =============================================================================
// VEGA v1.3 Flight Computer: FlightData.h
// One struct shared by every module, so fields never drift between them.
// State numbers match the MAGNIS ground station (FLIGHT_STATE_NAMES).
// =============================================================================
#pragma once
#include <Arduino.h>

enum FlightState : uint8_t {
  STATE_PAD_IDLE = 0,   // measuring ground pressure
  STATE_ARMED    = 1,   // on the pad, waiting for liftoff (pyro LIVE: RBF is out)
  STATE_BOOST    = 2,
  STATE_COAST    = 3,
  STATE_APOGEE   = 4,   // transient, deployment starts here
  STATE_DESCENT  = 5,   // shown as DROGUE_DESCENT on MAGNIS: under the parachute
  // 6 (MAIN_DESCENT) is not used: Vega is single deploy
  STATE_LANDED   = 7
};

inline const char* stateName(uint8_t s) {
  switch (s) {
    case STATE_PAD_IDLE: return "PAD_IDLE";
    case STATE_ARMED:    return "ARMED";
    case STATE_BOOST:    return "BOOST";
    case STATE_COAST:    return "COAST";
    case STATE_APOGEE:   return "APOGEE";
    case STATE_DESCENT:  return "DESCENT";
    case STATE_LANDED:   return "LANDED";
    default:             return "UNKNOWN";
  }
}

struct FlightData {
  uint32_t ms = 0;
  FlightState state = STATE_PAD_IDLE;

  // BMP180 (holds the last good value when a read fails)
  bool  baroValid = false;
  float pressurePa = NAN;
  float baroTempC = NAN;
  float altM = NAN;        // absolute, against SEA_LEVEL_PA
  float aglM = 0;          // against the measured ground pressure
  float maxAglM = 0;       // peak AGL since liftoff (or since a resume)
  float baroVelMps = 0;    // vertical speed from the barometer

  // MPU6050 (holds the last good value when a read fails)
  bool  imuValid = false;
  float ax = 0, ay = 0, az = 0, accelG = 0;   // g
  float gx = 0, gy = 0, gz = 0;               // deg/s, gyro bias removed
  float imuTempC = NAN;

  // Power and pyro
  float vbat = NAN;
  bool  cont1 = false, cont2 = false;         // e-match continuity
  uint8_t attempts1 = 0, attempts2 = 0;       // fire attempts per channel
  bool  gate1 = false, gate2 = false;         // gate output right now

  // Status
  bool sdLogging = false;
  bool loraOk = false;
  uint32_t bootCount = 0;
  uint8_t resetReason = 0;
  bool resumed = false;                       // this boot continued a flight
  bool pulleyMode = false;                    // RAM only, see Config.h (pulley test mode)
};
