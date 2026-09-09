#pragma once
#include <cstdint>
typedef int gpio_num_t;
constexpr int GPIO_NUM_NC=-1,GPIO_NUM_2=2,GPIO_NUM_1=1;
constexpr int GPIO_INTR_DISABLE=0,GPIO_MODE_INPUT=0,GPIO_PULLUP_DISABLE=0,GPIO_PULLDOWN_DISABLE=0;
struct gpio_config_t { int intr_type,mode;uint64_t pin_bit_mask;int pull_up_en,pull_down_en; };
extern int test_gpio[3];
inline int gpio_get_level(int pin) { return test_gpio[pin]; }
inline int gpio_config(gpio_config_t*) {return 0;}
