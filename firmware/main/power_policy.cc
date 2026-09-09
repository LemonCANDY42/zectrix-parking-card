#include "power_policy.h"
namespace manager {
uint32_t led_event_duration(LedEvent event) {
  switch(event) {
    case LedEvent::Connected: return 700;
    case LedEvent::Authorized: return 850;
    case LedEvent::Identify: return 1800;
    case LedEvent::Error: return 1200;
    default: return 0;
  }
}
uint8_t led_brightness(LedBase base, LedEvent event, uint64_t elapsed, uint64_t now) {
  if (elapsed < led_event_duration(event)) {
    switch(event) {
      case LedEvent::Connected: return (elapsed < 140 || (elapsed >= 300 && elapsed < 440)) ? 220 : 0;
      case LedEvent::Authorized: return elapsed < 650 ? 220 : 0;
      case LedEvent::Identify: return elapsed % 600 < 250 ? 230 : 0;
      case LedEvent::Error: return elapsed < 750 && elapsed % 250 < 100 ? 230 : 0;
      default: break;
    }
  }
  if (base == LedBase::Full) return 160;
  if (base == LedBase::Off) return 0;
  // Integer eased triangle, 3-second breathing cycle. No CPU PWM bit-banging.
  const auto phase = static_cast<uint32_t>(now % 3000);
  const auto rise = phase < 1500 ? phase : 3000-phase;
  return static_cast<uint8_t>(4 + (rise*rise*176)/(1500*1500));
}
}
