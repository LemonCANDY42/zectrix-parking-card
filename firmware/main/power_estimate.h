#pragma once
#include "power_history.h"
namespace manager {
struct PowerEstimate {
  enum class Reason { Data, Invalid, Low, Finishing };
  bool available = false;
  double low_hours = 0, high_hours = 0;
  Reason reason = Reason::Data;
};
// Same conservative observation gates as the browser; context must match the
// current radio state for the small on-device estimate.
PowerEstimate runtime_estimate(const std::deque<PowerReading>&, int percent,
                               int64_t now, int context);
PowerEstimate full_estimate(const std::deque<PowerReading>&, int percent, int64_t now);
}
