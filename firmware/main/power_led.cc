#include "power_led.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "zectrix_board_config.h"
namespace manager {
namespace {
struct Intent {
  LedBase base=LedBase::Off;
  LedEvent event=LedEvent::None;
  uint64_t at=0;
  bool stop=false;
};
Intent desired;
LedBase observed_base=LedBase::Off;
bool full_dismissed=false;
QueueHandle_t commands=nullptr;
SemaphoreHandle_t stopped=nullptr;
void task(void*) {
  Intent current;
  int previous=-1;
  while(true) {
    const auto before=static_cast<uint64_t>(esp_timer_get_time()/1000);
    const bool animate=current.base==LedBase::Charging || before-current.at<led_event_duration(current.event);
    xQueueReceive(commands,&current,previous<0 || animate ? pdMS_TO_TICKS(20) : portMAX_DELAY);
    if(current.stop) {
      ledc_stop(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_0,1);
      // Return to a held digital high before the main task enters deep sleep.
      gpio_reset_pin(ZECTRIX_POWER_LED);
      gpio_set_direction(ZECTRIX_POWER_LED,GPIO_MODE_OUTPUT);
      gpio_set_level(ZECTRIX_POWER_LED,1);
      gpio_hold_en(ZECTRIX_POWER_LED);
      xSemaphoreGive(stopped);
      vTaskSuspend(nullptr);
    }
    const auto now=static_cast<uint64_t>(esp_timer_get_time()/1000);
    const auto value=led_brightness(current.base,current.event,now-current.at,now);
    if(value!=previous) {
      if(value==0) ledc_stop(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_0,1);
      else {
        ledc_set_duty(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_0,255-value);
        ledc_update_duty(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_0);
      }
      previous=value;
    }
  }
}
}
void power_led_init() {
  gpio_hold_dis(ZECTRIX_POWER_LED);
  ledc_timer_config_t timer{};
  timer.speed_mode=LEDC_LOW_SPEED_MODE;timer.duty_resolution=LEDC_TIMER_8_BIT;
  timer.timer_num=LEDC_TIMER_0;timer.freq_hz=4000;timer.clk_cfg=LEDC_AUTO_CLK;
  ESP_ERROR_CHECK(ledc_timer_config(&timer));
  ledc_channel_config_t channel{};
  channel.gpio_num=ZECTRIX_POWER_LED;channel.speed_mode=LEDC_LOW_SPEED_MODE;
  channel.channel=LEDC_CHANNEL_0;channel.timer_sel=LEDC_TIMER_0;channel.duty=255;
  ESP_ERROR_CHECK(ledc_channel_config(&channel));
  commands=xQueueCreate(1,sizeof(Intent));stopped=xSemaphoreCreateBinary();
  ESP_ERROR_CHECK(commands && stopped ? ESP_OK : ESP_ERR_NO_MEM);
  ESP_ERROR_CHECK(xTaskCreate(task,"power_led",2048,nullptr,3,nullptr)==pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
void power_led_base(LedBase base) {
  observed_base=base;
  if(base!=LedBase::Full) full_dismissed=false;
  if(base==LedBase::Full && full_dismissed) base=LedBase::Off;
  if(desired.base==base) return;
  desired.base=base;xQueueOverwrite(commands,&desired);
}
void power_led_dismiss_full() {
  if(observed_base!=LedBase::Full) return;
  full_dismissed=true;
  power_led_base(observed_base);
}
void power_led_signal(LedEvent event) {
  desired.event=event;desired.at=esp_timer_get_time()/1000;
  xQueueOverwrite(commands,&desired);
}
bool power_led_sleep() {
  desired.stop=true;xQueueOverwrite(commands,&desired);
  // Acknowledgment establishes a single writer before GPIO hold / deep sleep.
  return xSemaphoreTake(stopped,pdMS_TO_TICKS(1000))==pdTRUE;
}
}
