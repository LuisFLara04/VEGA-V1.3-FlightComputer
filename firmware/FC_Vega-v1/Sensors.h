// =============================================================================
// VEGA v1.3 Flight Computer: Sensors.h
// BMP180 and MPU6050 register drivers (no libraries), battery and continuity.
//
// Why no sensor libraries: every read reports whether it worked, so a failed
// I2C transfer never becomes a plausible-looking number in the flight logic,
// and the BMP180 temperature is read once a second instead of every sample,
// which keeps a full sensor read inside the 20 ms tick.
// On a failed read the old values are kept and *Valid goes false.
// =============================================================================
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <math.h>
#include "Config.h"
#include "FlightData.h"

static bool baroPresent = false;
static bool imuPresent = false;
static float gyroBias[3] = {0, 0, 0};   // deg/s, set by calibrateGyro() or restored on resume

// ---------------------------------------------------------------- I2C helpers
static bool i2cWrite8(uint8_t addr, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

static bool i2cRead(uint8_t addr, uint8_t reg, uint8_t* buf, uint8_t len) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, len) != len) return false;
  for (uint8_t i = 0; i < len; i++) buf[i] = Wire.read();
  return true;
}

// A slave stuck mid-byte holds SDA low; up to 9 SCL clocks let it finish.
static void i2cRecoverBus() {
  pinMode(I2C_SDA_PIN, INPUT_PULLUP);
  pinMode(I2C_SCL_PIN, OUTPUT);
  for (int i = 0; i < 9 && digitalRead(I2C_SDA_PIN) == LOW; i++) {
    digitalWrite(I2C_SCL_PIN, LOW);
    delayMicroseconds(10);
    digitalWrite(I2C_SCL_PIN, HIGH);
    delayMicroseconds(10);
  }
  pinMode(I2C_SCL_PIN, INPUT_PULLUP);
  delay(2);
}

static void i2cStart() {
  i2cRecoverBus();
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, I2C_CLOCK_HZ);
  Wire.setTimeOut(I2C_TIMEOUT_MS);
}

// ---------------------------------------------------------------- BMP180
static int16_t  bmpAC1, bmpAC2, bmpAC3, bmpB1, bmpB2, bmpMB, bmpMC, bmpMD;
static uint16_t bmpAC4, bmpAC5, bmpAC6;
static int32_t  bmpB5 = 0;              // temperature term, refreshed every second
static uint32_t bmpLastTempMs = 0;
static bool     bmpHaveTemp = false;

static bool bmpBegin() {
  uint8_t id = 0;
  if (!i2cRead(BMP180_ADDR, 0xD0, &id, 1) || id != 0x55) return false;
  uint8_t c[22];
  if (!i2cRead(BMP180_ADDR, 0xAA, c, 22)) return false;
  for (int i = 0; i < 22; i += 2) {                         // datasheet: never 0x0000 or 0xFFFF
    uint16_t w = (c[i] << 8) | c[i + 1];
    if (w == 0x0000 || w == 0xFFFF) {
      Serial.printf("[BARO] invalid calibration word at 0x%02X\n", 0xAA + i);
      return false;
    }
  }
  auto s16 = [&](int i) { return (int16_t)((c[i] << 8) | c[i + 1]); };
  bmpAC1 = s16(0);  bmpAC2 = s16(2);  bmpAC3 = s16(4);
  bmpAC4 = (uint16_t)s16(6); bmpAC5 = (uint16_t)s16(8); bmpAC6 = (uint16_t)s16(10);
  bmpB1 = s16(12);  bmpB2 = s16(14);  bmpMB = s16(16);  bmpMC = s16(18);  bmpMD = s16(20);
  return true;
}

static bool bmpReadTemperature(float& tempC) {
  uint8_t b[2];
  if (!i2cWrite8(BMP180_ADDR, 0xF4, 0x2E)) return false;
  delay(5);
  if (!i2cRead(BMP180_ADDR, 0xF6, b, 2)) return false;
  int32_t ut = (b[0] << 8) | b[1];
  if (ut == 0 || ut == 0xFFFF) return false;               // stuck ADC (seen on a replaced part)
  int32_t x1 = ((ut - (int32_t)bmpAC6) * (int32_t)bmpAC5) >> 15;
  int32_t den = x1 + (int32_t)bmpMD;
  if (den == 0) return false;
  int32_t x2 = ((int32_t)bmpMC << 11) / den;
  int32_t b5 = x1 + x2;
  float t = ((b5 + 8) >> 4) / 10.0f;
  if (t < -40.0f || t > 85.0f) return false;               // outside the sensor's range
  bmpB5 = b5;                                              // pressure math depends on it
  tempC = t;
  return true;
}

// Bosch datasheet integer algorithm.
static bool bmpReadPressure(float& pressurePa) {
  const uint8_t oss = BMP180_OSS;
  uint8_t b[3];
  if (!i2cWrite8(BMP180_ADDR, 0xF4, 0x34 + (oss << 6))) return false;
  delay(2 + (3 << oss));
  if (!i2cRead(BMP180_ADDR, 0xF6, b, 3)) return false;
  int32_t up = (((int32_t)b[0] << 16) | ((int32_t)b[1] << 8) | b[2]) >> (8 - oss);

  int32_t b6 = bmpB5 - 4000;
  int32_t x1 = ((int32_t)bmpB2 * ((b6 * b6) >> 12)) >> 11;
  int32_t x2 = ((int32_t)bmpAC2 * b6) >> 11;
  int32_t x3 = x1 + x2;
  int32_t b3 = ((((int32_t)bmpAC1 * 4 + x3) << oss) + 2) / 4;
  x1 = ((int32_t)bmpAC3 * b6) >> 13;
  x2 = ((int32_t)bmpB1 * ((b6 * b6) >> 12)) >> 16;
  x3 = ((x1 + x2) + 2) >> 2;
  uint32_t b4 = ((uint32_t)bmpAC4 * (uint32_t)(x3 + 32768)) >> 15;
  if (b4 == 0) return false;
  uint32_t b7 = ((uint32_t)up - b3) * (uint32_t)(50000UL >> oss);
  int32_t p = (b7 < 0x80000000UL) ? (int32_t)((b7 * 2) / b4) : (int32_t)((b7 / b4) * 2);
  x1 = (p >> 8) * (p >> 8);
  x1 = (x1 * 3038) >> 16;
  x2 = (-7357 * p) >> 16;
  p += (x1 + x2 + 3791) >> 4;

  if (p < 30000 || p > 110000) return false;   // out of physical range: reject
  pressurePa = (float)p;
  return true;
}

// ---------------------------------------------------------------- MPU6050
static bool mpuBegin() {
  uint8_t who = 0;
  if (!i2cRead(MPU6050_ADDR, 0x75, &who, 1)) return false;
  if (who != 0x68) Serial.printf("[IMU] WHO_AM_I = 0x%02X (clone?), continuing\n", who);
  if (!i2cWrite8(MPU6050_ADDR, 0x6B, 0x80)) return false;   // reset
  delay(100);
  return i2cWrite8(MPU6050_ADDR, 0x6B, 0x01)                // wake, PLL on gyro X
      && i2cWrite8(MPU6050_ADDR, 0x19, 0x00)                // 1 kHz sample rate
      && i2cWrite8(MPU6050_ADDR, 0x1A, 0x03)                // DLPF 44 Hz
      && i2cWrite8(MPU6050_ADDR, 0x1B, 0x10)                // gyro +-1000 deg/s
      && i2cWrite8(MPU6050_ADDR, 0x1C, 0x18);               // accel +-16 g
}

static bool mpuRead(float a[3], float g[3], float& tempC) {
  uint8_t b[14];
  if (!i2cRead(MPU6050_ADDR, 0x3B, b, 14)) return false;
  bool allOnes = true;
  for (int i = 0; i < 14; i++) allOnes &= (b[i] == 0xFF);
  if (allOnes) return false;                                // floating bus
  auto s16 = [&](int i) { return (int16_t)((b[i] << 8) | b[i + 1]); };
  for (int i = 0; i < 3; i++) {
    a[i] = s16(2 * i) / 2048.0f;                             // LSB/g at +-16 g
    g[i] = s16(8 + 2 * i) / 32.8f;                           // LSB/(deg/s) at +-1000
  }
  tempC = s16(6) / 340.0f + 36.53f;
  return true;
}

// Board must be still (on the rail). Not run after an in-flight reset.
static void calibrateGyro() {
  if (!imuPresent) return;
  double sum[3] = {0, 0, 0};
  int n = 0;
  float a[3], g[3], t;
  for (int i = 0; i < GYRO_CAL_SAMPLES; i++) {
    if (mpuRead(a, g, t)) {
      for (int k = 0; k < 3; k++) sum[k] += g[k];
      n++;
    }
    delay(2);
  }
  if (n > GYRO_CAL_SAMPLES / 2)
    for (int k = 0; k < 3; k++) gyroBias[k] = sum[k] / n;
}

// ---------------------------------------------------------------- public API
static void sensorsBegin() {
  i2cStart();
  baroPresent = bmpBegin();
  imuPresent = mpuBegin();
  analogSetPinAttenuation(VBAT_PIN, ADC_11db);
  pinMode(PYRO1_CONT_PIN, INPUT);   // input-only pins, external 1k pull-downs (R9, R4)
  pinMode(PYRO2_CONT_PIN, INPUT);
}

static float altitudeFromPressure(float pressurePa, float referencePa) {
  return 44330.0f * (1.0f - powf(pressurePa / referencePa, 0.190295f));
}

static void readSensors(FlightData& d) {
  static uint8_t failTicks = 0;

  // BMP180
  bool baroOk = false;
  if (baroPresent) {
    if (!bmpHaveTemp || d.ms - bmpLastTempMs >= BMP180_TEMP_EVERY_MS) {
      float t;
      if (bmpReadTemperature(t)) {
        d.baroTempC = t;
        bmpHaveTemp = true;
        bmpLastTempMs = d.ms;
      } else {
        bmpHaveTemp = false;      // no pressure without a valid temperature; retry next tick
        d.baroTempC = NAN;
      }
    }
    float p;
    if (bmpHaveTemp && bmpReadPressure(p)) {
      d.pressurePa = p;
      d.altM = altitudeFromPressure(p, SEA_LEVEL_PA);
      baroOk = true;
    }
  }
  d.baroValid = baroOk;

  // MPU6050
  bool imuOk = false;
  if (imuPresent) {
    float a[3], g[3], t;
    if (mpuRead(a, g, t)) {
      d.ax = a[0]; d.ay = a[1]; d.az = a[2];
      d.accelG = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
      d.gx = g[0] - gyroBias[0];
      d.gy = g[1] - gyroBias[1];
      d.gz = g[2] - gyroBias[2];
      d.imuTempC = t;
      imuOk = true;
    }
  }
  d.imuValid = imuOk;

  // Both dead for a while: the bus is probably stuck, not one bad sample.
  if ((baroPresent || imuPresent) && !baroOk && !imuOk) {
    if (++failTicks >= I2C_FAIL_RECOVERY) {
      failTicks = 0;
      Wire.end();
      i2cStart();
      Serial.println("[I2C] bus recovery");
    }
  } else {
    failTicks = 0;
  }

  d.vbat = analogReadMilliVolts(VBAT_PIN) * VBAT_DIVIDER / 1000.0f;
  d.cont1 = digitalRead(PYRO1_CONT_PIN) == HIGH;
  d.cont2 = digitalRead(PYRO2_CONT_PIN) == HIGH;
}
