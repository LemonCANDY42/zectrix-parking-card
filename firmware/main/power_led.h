#pragma once
#include "power_policy.h"
namespace manager {
void power_led_init();
void power_led_base(LedBase base);
void power_led_dismiss_full();
void power_led_signal(LedEvent event);
bool power_led_sleep();
}
