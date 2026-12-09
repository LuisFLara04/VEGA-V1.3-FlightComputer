// =============================================================================
// VEGA v1.3 Flight Computer: Config.h
// Pins (from docs/VegaV1.3.pdf, Main.SchDoc) and every tunable constant.
// =============================================================================
#pragma once

#define VEGA_FW_VERSION "1.0.0"

// ---------------- Pins: ESP32-DevKitC-32E (U9) ----------------
#define I2C_SDA_PIN        21   // SNS_I2C_SDA (J3_6)
#define I2C_SCL_PIN        22   // SNS_I2C_SCL (J3_3)

#define SPI_SCK_PIN        18   // SNS_SPI_SCK  (J3_9), shared by SD and LoRa
#define SPI_MISO_PIN       19   // SNS_SPI_MISO (J3_8)
#define SPI_MOSI_PIN       23   // SNS_SPI_MOSI (J3_2)

#define SD_CS_PIN          13   // SD_CS     (J2_15)
#define SD_DETECT_PIN      32   // SD_DETECT (J2_7), informational only

#define LORA_CS_PIN         5   // RFM95W_CS    (J3_10)
#define LORA_RST_PIN       17   // RFM95W_RESET (J3_11)
#define LORA_DIO0_PIN      16   // RFM95W_INT   (J3_12)

#define PYRO1_GATE_PIN     27   // PYRO_CH1_GATE (J2_11), primary charge
#define PYRO2_GATE_PIN     14   // PYRO_CH2_GATE (J2_12), backup charge
#define PYRO1_CONT_PIN     35   // PYRO_CH1_CONT (J2_6), input only, HIGH = e-match intact
#define PYRO2_CONT_PIN     39   // PYRO_CH2_CONT (J2_4, SENSOR_VN), input only

#define VBAT_PIN           34   // VBAT_MON (J2_5), R12 100k / R11 47k divider
#define BUZZER_PIN         25   // BUZZER (J2_9), NTS4001 low-side switch, MLT-8530
#define LED_PIN            26   // WS2812 (J2_10), 3 x WS2812B in a chain
#define MPU_INT_PIN        33   // MPU6050_INT (J2_8), not used (polled)

// ---------------- Pulley test mode ----------------
// The flight thresholds cannot trigger on a 2.7 m pulley. Typing "pulley" on the
// USB serial (115200 baud) while on the pad (PAD_IDLE or ARMED) switches to the
// PULLEY_ values below; "flight" switches back. Every power-on reset (RBF, EN
// button, power cut) returns to the flight values. A brownout or watchdog reset
// keeps it, like the rest of the flight record, so the test goes on after an
// e-match pulls the battery down (VEGA_0030: CH1 browned out the board and CH2
// then never fired, because the reboot had dropped pulley mode). In flight there
// is no USB cable, so it cannot be switched on by accident. LED3 is magenta (not
// red) while ARMED in pulley mode. After LANDED (5 s still at the bottom) it
// re-arms by itself for the next pull, in the same log file.
#define PULLEY_BOOST_DEBOUNCE_MS  20      // 2 samples: the bench pulls were 40-200 ms above 1.8 g
#define PULLEY_MIN_APOGEE_AGL_M   1.5f
#define PULLEY_JINGLE_REST_MS     400     // pause between loops of the pulley-mode melody (Status.h)

// ---------------- Sensors ----------------
#define MPU6050_ADDR       0x68     // AD0 to GND through R16
#define BMP180_ADDR        0x77
#define I2C_CLOCK_HZ       400000
#define I2C_TIMEOUT_MS     50
#define I2C_FAIL_RECOVERY  10       // consecutive failed ticks before bus recovery
#ifndef BMP180_OSS
#define BMP180_OSS         1        // ~7.5 ms per pressure read, fits the 20 ms tick
#endif
#define BMP180_TEMP_EVERY_MS 1000   // temperature only changes slowly
#define SEA_LEVEL_PA       101325.0f
#define VBAT_DIVIDER       (147.0f / 47.0f)
#define GYRO_CAL_SAMPLES   200      // gyro bias at boot, board still on the rail

// ---------------- Flight logic (from IGNIS heavy_13 / v5) ----------------
#define GROUND_SETTLE_MS          2500    // BMP180 drifts ~20 Pa (1.7 m) in its first second
#define GROUND_CAL_SAMPLES        50      // valid pressure samples (~1 s) after the settle time
#define GROUND_TRACK_ALPHA        0.002f  // slow ground-pressure tracking while ARMED

#define BOOST_ACCEL_G             1.8f    // above measured pad handling noise
#define BOOST_DEBOUNCE_MS         250     // rejects hand jerks, accepts a real burn
#define MIN_APOGEE_AGL_M          30.0f   // peak AGL needed before any pyro fires
#define BOOST_BARO_CLIMB_MPS      15.0f   // barometric liftoff backup (dead IMU)
#define BOOST_BARO_SUSTAIN_MS     150
#define BARO_VEL_WINDOW_MS        200

#define BURNOUT_ACCEL_G           1.3f
#define BURNOUT_TIMEOUT_MS        4000    // force COAST if BOOST lasts this long

#define APOGEE_FALLING_SAMPLES    4
#define APOGEE_SAMPLE_MS          50
// Re-tune before every flight: OpenRocket burnout-to-apogee time plus margin.
#define APOGEE_TIMEOUT_MS         20000   // from burnout, deploy anyway

// Power-on reset with an in-flight record (power cut in flight): resume only if,
// over RESUME_CHECK_MS of barometer data (after RESUME_SETTLE_MS of BMP180
// warm-up), AGL >= MIN_APOGEE_AGL_M and the vertical speed is >=
// RESUME_MIN_SPEED_MPS (up or down). A parachute descent is ~5 m/s or more; the
// pad is ~0 even with a weather change (warm-up drift alone looked like ~2 m/s).
#define RESUME_SETTLE_MS          500
#define RESUME_CHECK_MS           1000
#define RESUME_MIN_SPEED_MPS      3.0f

#define LANDED_ALT_DELTA_M        2.0f
#define LANDED_STABLE_MS          5000

// ---------------- Pyro (single deploy, CH2 backup, as IGNIS v5) ----------------
#define PYRO_PULSE_MS             500     // per attempt
#define PYRO_RETRY_GAP_MS         500     // pulse end -> retry on the same channel
#define PYRO_MAX_ATTEMPTS         3       // per channel, including the first
#define PYRO_WINDOW_MS            10000   // no new attempt after this (from apogee / reboot)

// ---------------- LoRa: must match MAGNIS PROFILE_ROCKET ----------------
#define LORA_FREQ_HZ              915E6
#define LORA_SF                   9
#define LORA_BW_HZ                125E3
#define LORA_CR_DENOM             5
#define LORA_SYNC_WORD            0x12
#define LORA_PREAMBLE             8
// PA_BOOST. The SX1276 datasheet limits +20 dBm to a 1% duty cycle; Vega
// transmits ~89% of the time in flight, so 20 dBm is used only from liftoff
// to landing (a few minutes) and 17 dBm on the pad and after landing.
#define LORA_TX_POWER_DBM         17      // pad and after landing
#define LORA_TX_POWER_FLIGHT_DBM  20      // BOOST to DESCENT
#define LORA_SPI_HZ               4000000
#define LORA_TX_STUCK_MS          2000

// ---------------- Timing ----------------
#define TICK_MS                   20      // 50 Hz sensors, flight logic and logging
#define TLM_PAD_MS                1000
#define TLM_FLIGHT_MS             600     // 98-byte packet is ~533 ms on air at SF9
#define TLM_LANDED_MS             1000
#define LOG_LANDED_MS             1000    // 1 Hz logging after landing
#define LOG_FLUSH_MS              1000    // pad (PAD_IDLE) and after landing
#define LOG_FLUSH_FLIGHT_MS       200     // ARMED to DESCENT: lose at most 0.2 s on a power cut
#define LOG_FLUSH_PYRO_MS         100     // during the pyro window
#define SD_SPI_HZ                 4000000
#define SD_RETRY_MS               10000   // pad only: SD.begin() blocks ~2 s without a card
#define SERIAL_STATUS_MS          1000

// ---------------- Indicators ----------------
#define LED_BRIGHTNESS            24      // of 255
#define BUZZER_FREQ_HZ            2700    // MLT-8530 resonance
#define READY_EVERY_MS            3000    // pad, flight mode: one chirp = ready
#define ALARM_EVERY_MS            1500    // pad, flight mode: three fast beeps = alarm
#define VBAT_LOW_V                7.0f    // pad alarm below this (9 V battery)
