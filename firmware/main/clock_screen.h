#pragma once
#include "zectrix_canvas.h"
#include <cstdint>
#include <string>
#include <vector>
namespace manager {
struct ClockStyle {
  std::string format = "time", style = "digital", font = "unifont";
  int font_size = 16;
  bool hour12 = false, show_date = false, show_weekday = false;
};
struct ClockTime { int64_t now=0, parked=0, updated=0; int timezone=480; };
std::vector<std::string> clock_lines(const ClockStyle &, const ClockTime &);
void draw_clock(ZectrixCanvas &, int width, int height, const ClockStyle &, const ClockTime &);
}
