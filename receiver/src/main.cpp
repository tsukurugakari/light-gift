// Light Gift v0.01 receiver: ATOM LITE + Atomic PWM Base + halogen 12V 10W x1
// PWM pin G22 (expected; verify silkscreen/photo before applying 12V).
// Boot duty 0. Button (G39) starts self-test, then follows ESP-NOW waveform.
// No USB+12V simultaneous power assumed: button-only operation.
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "light_gift_logic.h"

static constexpr int kPwmPin = 22;         // G22 expected
static constexpr int kButtonPin = 39;      // ATOM LITE button, active low
static constexpr int kPwmFreq = 10000;     // official example 10 kHz
static constexpr int kPwmBits = 10;        // official example 10 bit
static constexpr float kDutyCap = 50.0f;  // first-run cap %
static constexpr uint8_t kChannel = 1;

static float currentDuty = 0.0f;
static volatile uint16_t rxDutyPermille = 0;
static volatile uint32_t rxLastMs = 0;
static volatile bool rxSeen = false;
static volatile uint32_t rxCount = 0;  // accepted packets
// The ESP-NOW receive callback runs in the Wi-Fi task, not in loop(), so the
// receive state is written and read under this lock.
static portMUX_TYPE rxMux = portMUX_INITIALIZER_UNLOCKED;

static void pwmWritePercent(float pct) {
  pct = lg::clampf(pct, 0.0f, kDutyCap);
  const uint32_t duty = (uint32_t)lroundf(pct / 100.0f * ((1 << kPwmBits) - 1));
#if defined(ESP_ARDUINO_VERSION) && ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  ledcWrite(kPwmPin, duty);
#else
  ledcWrite(0, duty);  // channel 0 (core 2.x)
#endif
}

static void handlePacket(const uint8_t* data, int len) {
  if (len != (int)sizeof(lg::Packet)) return;
  lg::Packet p;
  memcpy(&p, data, sizeof(p));
  if (p.magic != lg::kMagic) return;
  portENTER_CRITICAL(&rxMux);
  rxDutyPermille = p.duty_permille;
  rxLastMs = millis();
  rxSeen = true;
  rxCount++;
  portEXIT_CRITICAL(&rxMux);
}
#if defined(ESP_ARDUINO_VERSION) && ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
static void onRecv(const esp_now_recv_info_t*, const uint8_t* data, int len) {
  handlePacket(data, len);
}
#else
static void onRecv(const uint8_t*, const uint8_t* data, int len) {
  handlePacket(data, len);
}
#endif

enum class Mode { WaitButton, SelfTest, Follow };
static Mode mode = Mode::WaitButton;
static uint32_t testStartMs = 0;
static uint32_t lastTickMs = 0;
static bool prevButton = true;
static lg::FailsafeLatch failsafe;

static float selfTestTarget(float t) {
  // t seconds since test start.
  if (t < 5.0f) return 0.0f;                       // wait, confirm stays off
  if (t < 6.0f) return 30.0f * (t - 5.0f);         // soft start 0->30% in 1 s
  if (t < 16.0f) {                                  // 5% steps: 5,10,...,50 each 1 s
    int step = (int)(t - 6.0f);
    return 5.0f * (step + 1);
  }
  if (t < 46.0f) return lg::syntheticDutyPercent(t - 16.0f);  // synthetic flicker 30 s
  if (t < 49.0f) return 30.0f * (1.0f - (t - 46.0f) / 3.0f);  // fade out
  return -1.0f;                                     // done
}

void setup() {
  Serial.begin(115200);
  pinMode(kButtonPin, INPUT_PULLUP);
#if defined(ESP_ARDUINO_VERSION) && ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  ledcAttach(kPwmPin, kPwmFreq, kPwmBits);
#else
  ledcSetup(0, kPwmFreq, kPwmBits);
  ledcAttachPin(kPwmPin, 0);
#endif
  pwmWritePercent(0.0f);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_channel(kChannel, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() == ESP_OK) {
    esp_now_register_recv_cb(onRecv);
  } else {
    Serial.println("ESP-NOW init failed");
  }
  lastTickMs = millis();
  Serial.println("receiver ready: duty 0, press button for self-test");
}

void loop() {
  const uint32_t now = millis();
  const float dt = (now - lastTickMs) / 1000.0f;
  lastTickMs = now;

  const bool button = digitalRead(kButtonPin);
  const bool pressed = (prevButton && !button);
  prevButton = button;

  float target = 0.0f;
  if (mode == Mode::WaitButton) {
    target = 0.0f;
    if (pressed) {
      mode = Mode::SelfTest;
      testStartMs = now;
      Serial.println("self-test start");
    }
  } else if (mode == Mode::SelfTest) {
    const float t = (now - testStartMs) / 1000.0f;
    const float v = selfTestTarget(t);
    if (v < 0.0f) {
      mode = Mode::Follow;
      Serial.println("self-test done, following sender");
      target = 0.0f;
    } else {
      target = v;
    }
    if (pressed) {  // abort to follow mode
      mode = Mode::Follow;
      Serial.println("self-test aborted, following sender");
    }
  } else {  // Follow
    // Snapshot the receive state first, then take the current time, so the
    // packet can never look newer than "now".
    portENTER_CRITICAL(&rxMux);
    const bool seen = rxSeen;
    const uint16_t dutyPermille = rxDutyPermille;
    const uint32_t lastMs = rxLastMs;
    const uint32_t count = rxCount;
    portEXIT_CRITICAL(&rxMux);
    if (seen) {
      const float age = lg::secondsSince(millis(), lastMs);
      target = lg::failsafeTarget(failsafe, count, dutyPermille / 10.0f, age, 2.0f, 2.0f);
    } else {
      target = 0.0f;
    }
    if (pressed) {  // re-run self-test
      mode = Mode::SelfTest;
      testStartMs = now;
    }
  }

  // Slew limit: rise max 60%/s (soft start), fall max 120%/s.
  const float rate = (target > currentDuty) ? 60.0f : 120.0f;
  currentDuty = lg::slewLimit(currentDuty, lg::clampf(target, 0.0f, kDutyCap), rate, dt);
  pwmWritePercent(currentDuty);
  delay(5);
}
