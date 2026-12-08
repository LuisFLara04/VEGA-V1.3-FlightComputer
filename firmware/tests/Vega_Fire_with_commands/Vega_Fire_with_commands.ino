/*
  =============================================================================
  VEGA v1.3: pyro bench test (fire with serial commands)
  Based on the IGNIS v2 Fire_with_commands test, for both Vega channels.

  BENCH ONLY. Use a bulb, LED + resistor or a test e-match, never a charge.
  Serial Monitor at 115200, "No line ending" or "Newline" both work.

  Commands
    1 / 2  select channel (CH1 = primary, IO27 | CH2 = backup, IO14)
    a      arm the selected channel (starts the 20 s countdown)
    d      disarm / abort (gates LOW)
    f      fire the selected channel (only after the countdown)
    s      flight sequence: CH1 then CH2, exactly as the flight firmware
           (only after the countdown)
    c      cycle the gate GPIO drive strength (0..3); the flight firmware uses 1
    r      print the status line now

  What to check (README, Status):
    - At power-up neither channel fires (IO14 can glitch during boot).
    - The load switches fully with drive strength 1 (flight setting).
    - VBAT minimum during the pulse, and whether the board resets.
      After a reset the boot banner prints the reason: BROWNOUT means the
      battery sagged too far while firing.
  =============================================================================
*/
#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_system.h>

// Same pins and values as firmware/FC_Vega-v1/Config.h
#define PYRO1_GATE_PIN 27
#define PYRO2_GATE_PIN 14
#define PYRO1_CONT_PIN 35   // input only, HIGH = load connected
#define PYRO2_CONT_PIN 39   // input only (SENSOR_VN)
#define VBAT_PIN       34
#define VBAT_DIVIDER   (147.0f / 47.0f)

const unsigned long FIRE_DURATION_MS = 500;    // PYRO_PULSE_MS in the flight firmware
const unsigned long ARM_COUNTDOWN_MS = 20000;  // mandatory wait before fire is allowed

const uint8_t GATE[2] = {PYRO1_GATE_PIN, PYRO2_GATE_PIN};
const uint8_t CONT[2] = {PYRO1_CONT_PIN, PYRO2_CONT_PIN};

int channel = 0;                 // 0 = CH1, 1 = CH2
int driveCap = 1;                // GPIO_DRIVE_CAP_1, as in flight
bool armed = false;
bool fireReady = false;
unsigned long armStartMs = 0;
unsigned long lastCountdownPrint = 0;

float readVbat() {
  return analogReadMilliVolts(VBAT_PIN) * VBAT_DIVIDER / 1000.0f;
}

// The e-match, the continuity opto and the gate driver all run from VBAT.
// On USB alone VBAT only shows ~2 V leaking back through the regulators,
// so continuity reads LOW and firing does nothing.
const float VBAT_MIN_PYRO_V = 6.0f;
void warnIfNoBattery() {
  if (readVbat() < VBAT_MIN_PYRO_V)
    Serial.printf("WARNING: VBAT %.2f V. No battery? Continuity and firing need the battery "
                  "connected and switched on; USB alone cannot power the pyro circuit.\n", readVbat());
}

const char* resetReasonName(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:  return "POWERON";
    case ESP_RST_SW:       return "SW";
    case ESP_RST_PANIC:    return "PANIC";
    case ESP_RST_INT_WDT:  return "INT_WDT";
    case ESP_RST_TASK_WDT: return "TASK_WDT";
    case ESP_RST_WDT:      return "WDT";
    case ESP_RST_BROWNOUT: return "BROWNOUT  <-- battery sagged while firing?";
    default:               return "OTHER";
  }
}

void gatesLow() {
  digitalWrite(PYRO1_GATE_PIN, LOW);
  digitalWrite(PYRO2_GATE_PIN, LOW);
}

void applyDrive() {
  for (int ch = 0; ch < 2; ch++)
    gpio_set_drive_capability((gpio_num_t)GATE[ch], (gpio_drive_cap_t)driveCap);
}

void printMenu() {
  Serial.println();
  Serial.println("Commands:");
  Serial.println("  1 / 2 = select channel 1 (primary) or 2 (backup)");
  Serial.println("  a = ARM selected channel (starts 20 s countdown)");
  Serial.println("  d = DISARM / ABORT");
  Serial.println("  f = FIRE selected channel (after countdown)");
  Serial.println("  s = FLIGHT SEQUENCE: CH1 then CH2 (after countdown)");
  Serial.println("  c = cycle gate drive strength 0..3 (flight uses 1)");
  Serial.println("  r = status now");
  Serial.println();
}

void setup() {
  // Gates LOW before anything else, as in the flight firmware.
  for (int ch = 0; ch < 2; ch++) {
    digitalWrite(GATE[ch], LOW);
    pinMode(GATE[ch], OUTPUT);
    digitalWrite(GATE[ch], LOW);
    pinMode(CONT[ch], INPUT);     // external 1k pull-downs on the board
  }
  applyDrive();
  analogSetPinAttenuation(VBAT_PIN, ADC_11db);

  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("====================================");
  Serial.println(" VEGA v1.3 PYRO BENCH TEST");
  Serial.println("====================================");
  Serial.printf("Reset reason: %s\n", resetReasonName(esp_reset_reason()));
  Serial.println("BOTH GATES FORCED LOW (SAFE) ON BOOT.");
  Serial.printf("Selected: CH%d | gate drive strength: %d | VBAT %.2f V\n", channel + 1, driveCap,
                readVbat());
  warnIfNoBattery();
  printMenu();
}

void reportStatus() {
  Serial.printf("CH1 CONT: %s | CH2 CONT: %s | GATES: %s/%s | VBAT %.2f V | SEL CH%d | "
                "DRIVE %d | ARMED: %s | FIRE-READY: %s\n",
                digitalRead(PYRO1_CONT_PIN) ? "HIGH-LOAD" : "LOW-OPEN",
                digitalRead(PYRO2_CONT_PIN) ? "HIGH-LOAD" : "LOW-OPEN",
                digitalRead(PYRO1_GATE_PIN) ? "HIGH" : "low",
                digitalRead(PYRO2_GATE_PIN) ? "HIGH" : "low",
                readVbat(), channel + 1, driveCap, armed ? "YES" : "NO", fireReady ? "YES" : "NO");
}

void disarm(const char* reason) {
  armed = false;
  fireReady = false;
  gatesLow();
  Serial.printf("DISARMED (%s). Gates forced LOW.\n", reason);
}

bool checkReady() {
  if (fireReady) return true;
  if (armed) {
    unsigned long remaining = (ARM_COUNTDOWN_MS - (millis() - armStartMs)) / 1000;
    Serial.printf("REFUSED: countdown not finished. ~%lus remaining.\n", remaining + 1);
  } else {
    Serial.println("REFUSED: not armed. Send 'a' first.");
  }
  return false;
}

// One pulse. Samples VBAT and continuity during the pulse instead of a bare
// delay(), so the sag on the battery is visible. Returns early on 'd'.
bool pulse(int ch) {
  bool contBefore = digitalRead(CONT[ch]);
  float vBefore = readVbat();
  float vMin = vBefore;
  Serial.printf(">>> FIRING CH%d (cont %s, VBAT %.2f V) <<<\n", ch + 1,
                contBefore ? "HIGH" : "LOW", vBefore);

  unsigned long start = millis();
  digitalWrite(GATE[ch], HIGH);
  while (millis() - start < FIRE_DURATION_MS) {
    float v = readVbat();
    if (v < vMin) vMin = v;
    while (Serial.available()) {
      if (Serial.read() == 'd') {
        gatesLow();
        Serial.println("ABORTED during pulse.");
        return false;
      }
    }
  }
  digitalWrite(GATE[ch], LOW);

  delay(250);   // let the opto settle before reading continuity again
  bool contAfter = digitalRead(CONT[ch]);
  Serial.printf(">>> CH%d PULSE DONE. VBAT min %.2f V (drop %.2f V). CONT %s -> %s%s <<<\n",
                ch + 1, vMin, vBefore - vMin, contBefore ? "HIGH" : "LOW",
                contAfter ? "HIGH" : "LOW",
                contBefore && !contAfter ? " (load burned open: ignition)" :
                contBefore && contAfter  ? " (still intact: flight would retry)" : "");
  return true;
}

void fireSelected() {
  if (!checkReady()) return;
  pulse(channel);
  disarm("auto, after firing");
  Serial.println("Send 'a' to arm again.");
}

// Same order and timing as the flight firmware: CH2 starts when CH1 ends.
void fireSequence() {
  if (!checkReady()) return;
  Serial.println(">>> FLIGHT SEQUENCE: CH1 then CH2 <<<");
  if (pulse(0)) pulse(1);
  disarm("auto, after sequence");
  Serial.println("Send 'a' to arm again.");
}

void handleCountdown() {
  if (!armed || fireReady) return;
  unsigned long elapsed = millis() - armStartMs;
  if (elapsed >= ARM_COUNTDOWN_MS) {
    fireReady = true;
    Serial.println(">>> COUNTDOWN COMPLETE. FIRE-READY. 'f' = fire CH, 's' = sequence, "
                   "'d' = abort. <<<");
    return;
  }
  if (millis() - lastCountdownPrint >= 1000) {
    lastCountdownPrint = millis();
    Serial.printf("ARMED - countdown: %lus remaining...\n", (ARM_COUNTDOWN_MS - elapsed) / 1000 + 1);
  }
}

void loop() {
  if (Serial.available()) {
    char c = Serial.read();
    switch (c) {
      case '1':
      case '2':
        if (armed) {
          Serial.println("Disarm first ('d') to change channel.");
        } else {
          channel = c - '1';
          Serial.printf("Selected CH%d.\n", channel + 1);
        }
        break;
      case 'a':
        if (armed) {
          Serial.println("Already armed / counting down.");
        } else {
          armed = true;
          fireReady = false;
          armStartMs = millis();
          lastCountdownPrint = 0;
          Serial.printf("ARMED CH%d. 20 s countdown started. Send 'd' anytime to abort.\n",
                        channel + 1);
          warnIfNoBattery();
        }
        break;
      case 'd': disarm("manual"); break;
      case 'f': fireSelected(); break;
      case 's': fireSequence(); break;
      case 'c':
        driveCap = (driveCap + 1) % 4;
        applyDrive();
        Serial.printf("Gate drive strength now %d%s.\n", driveCap,
                      driveCap == 1 ? " (flight setting)" : "");
        break;
      case 'r': reportStatus(); break;
      default: break;   // ignore newlines and other characters
    }
  }

  handleCountdown();

  static unsigned long lastReport = 0;
  if (millis() - lastReport >= 1000) {
    lastReport = millis();
    reportStatus();
  }
}
