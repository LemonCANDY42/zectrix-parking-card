#include "note4_core.h"
#include <cassert>
#include <iostream>
using namespace note4;
int main() {
  Policy p;
  p.timezone_minutes = 0;
  assert(next_due(p, 86400, 0) == 0);
  p.interval_s = 300;
  assert(next_due(p, 86400, 86400) == 86700);
  assert(next_due(p, 87001, 86400) == 87300);
  assert(next_due(p, 86000, 86400) == 86300);
  assert(next_due(p, 0, 0) == 0);
  p.has_clock = true;
  assert(next_due(p, 86401, 86400) == 86460);
  p.quiet_enabled = true;
  assert(quiet_at(p, 86400));
  assert(!quiet_at(p, 86400 + 12 * 3600));
  assert(next_due(p, 86400, 86400) == 86400 + 7 * 3600);
  p = {};
  p.timezone_minutes = 0;
  p.daily_minutes = {1, 1439};
  assert(next_due(p, 86460, 0) == 86400 + 1439 * 60);
  Lifecycle life;
  life.state = State::Display;
  assert(life.can_sleep(30000, false));
  life.busy = 1;
  assert(!life.can_sleep(30000, false));
  life.busy = 0;
  life.request(Button);
  life.request(Client);
  assert(!life.can_sleep(30000, false));
  assert(life.take_refresh() == (Button | Client));
  life.state = State::Management;
  life.powered_management = true;
  assert(!life.can_sleep(300000, true));
  assert(life.can_sleep(300000, false));
  ButtonTracker b(true);
  assert(b.update(true, 3000) == Gesture::None);
  b.update(false, 3010);
  b.update(true, 4000);
  b.update(false, 4100);
  assert(b.update(false, 4500) == Gesture::Click);
  b.update(true, 5000);
  assert(b.update(true, 7000) == Gesture::LongPress);
  b.update(false, 7100);
  assert(b.update(false, 8000) == Gesture::None);
  b.update(true, 9000);
  b.update(false, 9100);
  b.update(true, 9200);
  assert(b.update(false, 9300) == Gesture::DoubleClick);
  ButtonTracker menu;
  menu.update(true, 100, true);
  assert(menu.update(false, 150, true) == Gesture::Click);
  assert(menu.update(false, 600, true) == Gesture::None);
  menu.update(true, 700, true);
  assert(menu.update(true, 2700, true) == Gesture::LongPress);
  assert(menu.update(false, 2800, true) == Gesture::None);
  std::vector<uint8_t> before(15000, 255), after = before;
  assert(dirty_rect(before, after).width == 0);
  after[66 * 50 + 2] = 0;
  after[90 * 50 + 3] = 0;
  auto dirty = dirty_rect(before, after);
  assert(dirty.x == 16 && dirty.y == 66 && dirty.width == 16 &&
         dirty.height == 25);
  after = before;
  after.back() = 0;
  dirty = dirty_rect(before, after);
  assert(dirty.x == 392 && dirty.y == 299 && dirty.width == 8 &&
         dirty.height == 1);
  assert(dirty_rect({}, after).width == 400);
  Transfer t;
  const uint8_t bytes[] = {1, 2, 3, 4};
  assert(!t.begin(Transfer::max_bytes + 1, 0));
  assert(t.begin(4, crc32(bytes, 4)));
  assert(!t.append(2, bytes + 2, 2));
  assert(t.append(0, bytes, 2));
  assert(t.append(0, bytes, 2));
  assert(!t.append(0, bytes + 1, 2));
  assert(!t.complete());
  assert(t.append(2, bytes + 2, 2));
  assert(t.complete());
  t.begin(4, 0);
  t.append(0, bytes, 4);
  assert(!t.complete());
  std::cout
      << "Core lifecycle, scheduler, gestures and transfer tests passed\n";
}
