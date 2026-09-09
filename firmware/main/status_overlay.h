#pragma once
#include "zectrix_canvas.h"
#include <string>
#include <vector>
namespace manager {
struct StatusOverlay {
  static constexpr int x=240, y=8, width=152, height=88;
  int percent=-1, charge=0;
  bool woke=false, powered_idle=false;
  bool wifi=false, bluetooth=false, scheduled=false, muted=true;
  std::string estimate;
};
void draw_status_overlay(ZectrixCanvas &, const StatusOverlay &);
// Replaces only the fixed rectangle; gray backgrounds keep all other nibbles.
bool composite_status_overlay(std::vector<uint8_t> &, const StatusOverlay &);
}
