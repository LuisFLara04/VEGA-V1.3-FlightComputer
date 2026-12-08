/*
  =============================================================================
  VEGA v1.3: BMP180 check
  Prints everything needed to tell a firmware problem from a sensor problem:
    1. I2C scan (expect 0x68 MPU6050 and 0x77 BMP180, nothing else)
    2. Chip ID (expect 0x55) and the 11 factory calibration words
       (none may be 0x0000 or 0xFFFF)
    3. Every 500 ms: raw UT/UP, temperature, and pressure at OSS 0 and OSS 3

  Same math as firmware/FC_Vega-v1/Sensors.h (checked against the Bosch
  datasheet example: 15.0 C, 69964 Pa).

  What a good sensor shows on the bench:
    - Temperature close to the room (20-30 C), rising a little as it warms.
    - Pressure steady within a few Pa between lines, and close to the local
      station pressure (about 840 hPa at 1550 m, 775 hPa at 2240 m); compare
      with a phone barometer in the same room.
    - UT changing a little between lines; 0 or 65535 means a stuck ADC.
    - OSS 0 and OSS 3 agree within ~10 Pa.
  Serial Monitor at 115200.
  =============================================================================
*/
#include <Arduino.h>
#include <Wire.h>

#define I2C_SDA_PIN 21
#define I2C_SCL_PIN 22
#define BMP180_ADDR 0x77

int16_t AC1, AC2, AC3, calB1, calB2, MB, MC, MD;
uint16_t AC4, AC5, AC6;

bool readRegs(uint8_t reg, uint8_t* buf, uint8_t len) {
  Wire.beginTransmission(BMP180_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)BMP180_ADDR, len) != len) return false;
  for (uint8_t i = 0; i < len; i++) buf[i] = Wire.read();
  return true;
}

bool writeReg(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(BMP180_ADDR);
  Wire.write(reg);
  Wire.write(v);
  return Wire.endTransmission() == 0;
}

void i2cScan() {
  Serial.print("I2C scan:");
  int n = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) { Serial.printf(" 0x%02X", a); n++; }
  }
  Serial.printf("  (%d devices)\n", n);
}

bool readCalibration() {
  uint8_t c[22];
  if (!readRegs(0xAA, c, 22)) return false;
  const char* names[11] = {"AC1", "AC2", "AC3", "AC4", "AC5", "AC6", "B1", "B2", "MB", "MC", "MD"};
  bool ok = true;
  uint16_t w[11];
  for (int i = 0; i < 11; i++) {
    w[i] = (c[2 * i] << 8) | c[2 * i + 1];
    bool bad = (w[i] == 0x0000 || w[i] == 0xFFFF);
    ok &= !bad;
    if (i < 3 || i > 5) Serial.printf("  %-3s = %6d (0x%04X)%s\n", names[i], (int16_t)w[i], w[i], bad ? "  <-- BAD" : "");
    else                Serial.printf("  %-3s = %6u (0x%04X)%s\n", names[i], w[i], w[i], bad ? "  <-- BAD" : "");
  }
  AC1 = w[0]; AC2 = w[1]; AC3 = w[2]; AC4 = w[3]; AC5 = w[4]; AC6 = w[5];
  calB1 = w[6];  calB2 = w[7];  MB = w[8];  MC = w[9];  MD = w[10];
  return ok;
}

bool readUT(int32_t& ut) {
  uint8_t b[2];
  if (!writeReg(0xF4, 0x2E)) return false;
  delay(5);
  if (!readRegs(0xF6, b, 2)) return false;
  ut = (b[0] << 8) | b[1];
  return true;
}

bool readUP(uint8_t oss, int32_t& up) {
  uint8_t b[3];
  if (!writeReg(0xF4, 0x34 + (oss << 6))) return false;
  delay(2 + (3 << oss));
  if (!readRegs(0xF6, b, 3)) return false;
  up = (((int32_t)b[0] << 16) | ((int32_t)b[1] << 8) | b[2]) >> (8 - oss);
  return true;
}

int32_t computeB5(int32_t ut) {
  int32_t x1 = ((ut - (int32_t)AC6) * (int32_t)AC5) >> 15;
  int32_t x2 = ((int32_t)MC << 11) / (x1 + (int32_t)MD);
  return x1 + x2;
}

int32_t computeP(int32_t up, int32_t b5, uint8_t oss) {
  int32_t b6 = b5 - 4000;
  int32_t x1 = ((int32_t)calB2 * ((b6 * b6) >> 12)) >> 11;
  int32_t x2 = ((int32_t)AC2 * b6) >> 11;
  int32_t x3 = x1 + x2;
  int32_t b3 = ((((int32_t)AC1 * 4 + x3) << oss) + 2) / 4;
  x1 = ((int32_t)AC3 * b6) >> 13;
  x2 = ((int32_t)calB1 * ((b6 * b6) >> 12)) >> 16;
  x3 = ((x1 + x2) + 2) >> 2;
  uint32_t b4 = ((uint32_t)AC4 * (uint32_t)(x3 + 32768)) >> 15;
  uint32_t b7 = ((uint32_t)up - b3) * (uint32_t)(50000UL >> oss);
  int32_t p = (b7 < 0x80000000UL) ? (int32_t)((b7 * 2) / b4) : (int32_t)((b7 / b4) * 2);
  x1 = (p >> 8) * (p >> 8);
  x1 = (x1 * 3038) >> 16;
  x2 = (-7357 * p) >> 16;
  return p + ((x1 + x2 + 3791) >> 4);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n=== VEGA BMP180 check ===");
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, 100000);   // slow and simple for the check
  i2cScan();

  uint8_t id = 0;
  bool idOk = readRegs(0xD0, &id, 1);
  Serial.printf("Chip ID: %s0x%02X (expect 0x55)\n", idOk ? "" : "READ FAILED ", id);
  Serial.println("Calibration:");
  if (!readCalibration()) Serial.println("  CALIBRATION INVALID: sensor EEPROM or I2C read problem");
  Serial.println("\n    UT   UP(oss0)  UP(oss3)   T(C)   P0(Pa)   P3(Pa)   P3-P0");
}

void loop() {
  int32_t ut, up0, up3;
  if (!readUT(ut) || !readUP(0, up0) || !readUP(3, up3)) {
    Serial.println("I2C read failed");
    delay(500);
    return;
  }
  int32_t b5 = computeB5(ut);
  float t = ((b5 + 8) >> 4) / 10.0f;
  int32_t p0 = computeP(up0, b5, 0);
  int32_t p3 = computeP(up3, b5, 3);
  // UT stuck at 0 or 65535 means the temperature ADC is not converting (check
  // VDD, pin 2, and VDDIO, pin 3, both 3.3 V). The pressure columns are then
  // wrong too, because the compensation uses the temperature.
  const char* flag = (ut == 0 || ut == 0xFFFF) ? "  <-- TEMPERATURE STUCK, pressure invalid"
                   : (t < -40 || t > 85)       ? "  <-- TEMPERATURE OUT OF RANGE"
                   : "";
  Serial.printf("%6ld  %8ld  %8ld  %5.1f  %7ld  %7ld  %6ld%s\n", (long)ut, (long)up0, (long)up3, t,
                (long)p0, (long)p3, (long)(p3 - p0), flag);
  delay(500);
}
