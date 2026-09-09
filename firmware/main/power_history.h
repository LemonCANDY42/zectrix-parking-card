#pragma once
#include "manager.h"
#include <deque>
namespace manager {
// This is observation history, never a battery health/fuel-gauge measurement.
enum class PowerReason : int { Sample = 0, Transition = 1, ColdStart = 2, ClockChange = 3 };
struct PowerReading {
  uint32_t sequence = 0;
  int64_t epoch = 0;
  uint32_t session = 0;
  uint32_t uptime = 0;
  int millivolts = 0;
  int percent = -1;
  int charge = 0;
  int context = 0; // bit 0 Wi-Fi, bit 1 BLE; 0 radios off
  PowerReason reason = PowerReason::Sample;
};
class PowerHistory {
public:
  static constexpr size_t capacity = 512;
  bool init(bool storage_healthy);
  bool append(PowerReading reading);
  bool clear(bool storage_healthy);
  Json json() const;
  const std::deque<PowerReading> &readings() const { return readings_; }
  bool healthy() const { return healthy_; }
  uint32_t revision() const { return revision_; }
private:
  bool persist(const std::deque<PowerReading>&, uint32_t revision);
  bool load(const char *path, std::deque<PowerReading>&, uint32_t& revision);
  std::deque<PowerReading> readings_;
  uint32_t revision_ = 0;
  bool healthy_ = true, current_valid_ = false;
};
}
