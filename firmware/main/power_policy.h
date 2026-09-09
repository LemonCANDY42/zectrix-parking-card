#pragma once
#include <cstdint>
namespace manager {
enum class LedBase : uint8_t { Off, Charging, Full };
enum class LedEvent : uint8_t { None, Connected, Authorized, Identify, Error };
uint8_t led_brightness(LedBase base, LedEvent event, uint64_t elapsed_ms, uint64_t now_ms);
uint32_t led_event_duration(LedEvent event);
}
