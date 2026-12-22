// Light Gift v0.01 sender: AtomS3R + Unit Light U021 (Grove white -> G1)
// Brighter = smaller raw. Broadcasts target duty via ESP-NOW at 50 Hz.
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "light_gift_logic.h"

static constexpr int kSensorPin = 1;       // G1
static constexpr uint8_t kChannel = 1;
static uint8_t kBroadcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};

static float filtered = 2550.0f;
static float baseline = 2550.0f;
static uint32_t seq = 0;
static uint32_t lastSampleMs = 0;
static uint32_t lastSendMs = 0;
static uint32_t lastLogMs = 0;

void setup() {
  Serial.begin(115200);
  delay(300);
  analogReadResolution(12);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_channel(kChannel, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    return;
  }
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, kBroadcast, 6);
  peer.channel = kChannel;
  peer.encrypt = false;
  esp_now_add_peer(&peer);
  filtered = baseline = (float)analogRead(kSensorPin);
  Serial.println("sender ready: U021 on G1, ESP-NOW broadcast ch1, 50Hz");
}

void loop() {
  const uint32_t now = millis();
  // Sample at 200 Hz, low-pass tau=0.053s (~3 Hz cutoff) to keep 0.5-3 Hz flicker.
  if (now - lastSampleMs >= 5) {
    const float dt = (now - lastSampleMs) / 1000.0f;
    lastSampleMs = now;
    const float raw = (float)analogRead(kSensorPin);
    filtered = lg::lowpassStep(filtered, raw, dt, 0.053f);
    // Slow baseline (tau 20 s), only while flame plausibly present.
    if (filtered > 1500.0f && filtered < 3200.0f) {
      baseline = lg::lowpassStep(baseline, filtered, dt, 20.0f);
    }
  }
  if (now - lastSendMs >= 20) {  // 50 Hz
    lastSendMs = now;
    const float duty = lg::mapDutyPercent(filtered, baseline);
    lg::Packet p{};
    p.magic = lg::kMagic;
    p.seq = seq++;
    p.duty_permille = (uint16_t)lroundf(duty * 10.0f);
    p.brightness_permille = (uint16_t)lroundf(
        lg::clampf((baseline - filtered) / 160.0f, -1.0f, 1.0f) * 500.0f + 500.0f);
    p.flags = (filtered < 3900.0f) ? 1 : 0;
    esp_now_send(kBroadcast, (const uint8_t*)&p, sizeof(p));
    if (now - lastLogMs >= 500) {
      lastLogMs = now;
      Serial.printf("raw_f=%.0f baseline=%.0f duty=%.1f%% flame=%d\n",
                    filtered, baseline, duty, (int)p.flags);
    }
  }
}
