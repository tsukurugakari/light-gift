#pragma once
#include <cstdint>
#include <cmath>

namespace lg {

inline float clampf(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

// One-pole low-pass. dt and tau in seconds.
inline float lowpassStep(float prev, float input, float dt_s, float tau_s) {
  if (tau_s <= 0.0f) return input;
  const float alpha = dt_s / (tau_s + dt_s);
  return prev + alpha * (input - prev);
}

// U021: brighter = smaller raw. Returns duty percent.
// filtered_raw: low-passed ADC value. baseline_raw: slow mean while flame present.
// Centre duty 32.5%, flicker mapped over +/-12.5% (20..45%).
// Near saturation (flame out / dark) fades to 0.
inline float mapDutyPercent(float filtered_raw, float baseline_raw) {
  if (filtered_raw >= 3900.0f) return 0.0f;
  float flicker = (baseline_raw - filtered_raw) / 160.0f;  // + = brighter than mean
  flicker = clampf(flicker, -1.0f, 1.0f);
  float duty = 32.5f + 12.5f * flicker;
  // Dimming region: raw 3200..3900 scales duty down to zero (flame dying / removed).
  if (filtered_raw > 3200.0f) {
    duty *= clampf((3900.0f - filtered_raw) / 700.0f, 0.0f, 1.0f);
  }
  return clampf(duty, 0.0f, 50.0f);
}

// Limit duty change rate (% per second).
inline float slewLimit(float current, float target, float max_rate_per_s, float dt_s) {
  const float max_step = max_rate_per_s * dt_s;
  return current + clampf(target - current, -max_step, max_step);
}

// Receiver fail-safe: after timeout, fade to zero over fade_s.
inline float failsafeDuty(float last_duty, float seconds_since_packet,
                          float timeout_s = 2.0f, float fade_s = 2.0f) {
  if (seconds_since_packet <= timeout_s) return last_duty;
  const float k = clampf(1.0f - (seconds_since_packet - timeout_s) / fade_s, 0.0f, 1.0f);
  return last_duty * k;
}

// Seconds since the last packet. If the packet was stamped after now_ms was taken
// (receive callback ran in between), treat it as just received instead of letting
// the unsigned subtraction wrap to ~49 days.
inline float secondsSince(uint32_t now_ms, uint32_t last_ms) {
  const int32_t d = (int32_t)(now_ms - last_ms);
  return d > 0 ? d / 1000.0f : 0.0f;
}

// Synthetic flicker for receiver self-test: sum of sines in 0.5..3 Hz band.
// Returns duty percent around centre 30%, amplitude +/-10%.
inline float syntheticDutyPercent(float t_s) {
  const float v = 0.55f * std::sin(2.0f * 3.14159265f * 0.7f * t_s)
                + 0.30f * std::sin(2.0f * 3.14159265f * 1.3f * t_s + 1.7f)
                + 0.15f * std::sin(2.0f * 3.14159265f * 2.6f * t_s + 4.1f);
  return clampf(30.0f + 10.0f * v, 0.0f, 50.0f);
}

struct __attribute__((packed)) Packet {
  uint32_t magic;              // 'LGFT'
  uint32_t seq;
  uint16_t duty_permille;      // 0..500 (0..50.0%)
  uint16_t brightness_permille;// normalized brightness 0..1000 (informational)
  uint8_t flags;               // bit0: flame present
  uint8_t reserved;
};
constexpr uint32_t kMagic = 0x4C474654u;  // LGFT

}  // namespace lg
