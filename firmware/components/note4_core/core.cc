#include "note4_core.h"
#include <algorithm>
#include <cstring>
#include <limits>
namespace note4 {
static int64_t day_start(int64_t epoch, int tz) {
  int64_t local = epoch + tz * 60;
  return local - local % 86400 - tz * 60;
}
bool quiet_at(const Policy &p, int64_t epoch) {
  if (!p.quiet_enabled || epoch <= 0 || p.quiet_start == p.quiet_end)
    return false;
  int minute = int((epoch + p.timezone_minutes * 60) % 86400) / 60;
  return p.quiet_start < p.quiet_end
             ? minute >= p.quiet_start && minute < p.quiet_end
             : minute >= p.quiet_start || minute < p.quiet_end;
}
int64_t next_due(const Policy &p, int64_t now, int64_t last_interval) {
  if (now <= 0)
    return 0;
  const int64_t never = std::numeric_limits<int64_t>::max();
  int64_t due = never;
  if (p.interval_s >= 60) {
    // After clock changes or overdue work, schedule once in the future; no
    // replay storm.
    int64_t base =
        last_interval > 0 && last_interval <= now ? last_interval : now;
    int64_t steps = (now - base) / p.interval_s + 1;
    due = base + steps * p.interval_s;
  }
  if (p.has_clock)
    due = std::min(due, now - now % 60 + 60);
  for (int minute : p.daily_minutes) {
    if (minute < 0 || minute >= 1440)
      continue;
    int64_t candidate = day_start(now, p.timezone_minutes) + minute * 60;
    if (candidate <= now)
      candidate += 86400;
    due = std::min(due, candidate);
  }
  if (due == never)
    return 0;
  if (quiet_at(p, due)) {
    int64_t end = day_start(due, p.timezone_minutes) + p.quiet_end * 60;
    if (end <= due)
      end += 86400;
    due = end;
  }
  return due;
}
bool Lifecycle::can_sleep(uint64_t now, bool external_power) const {
  if (busy || pending || state == State::Refreshing || state == State::Boot ||
      state == State::Off)
    return false;
  if (state == State::Management && external_power && powered_management)
    return false;
  uint64_t timeout = state == State::Management ? 300000 : 30000;
  return now >= last_activity_ms && now - last_activity_ms >= timeout;
}
uint32_t Lifecycle::take_refresh() {
  if (busy || state == State::Refreshing || state == State::Off ||
      state == State::Sleeping)
    return 0;
  uint32_t reasons = pending;
  pending = 0;
  return reasons;
}
Gesture ButtonTracker::update(bool down, uint64_t now, bool immediate_click) {
  if (!armed_) {
    if (!down) {
      armed_ = true;
      down_ = false;
    }
    return Gesture::None;
  }
  if (down != down_) {
    down_ = down;
    if (down) {
      pressed_ = now;
      long_sent_ = false;
    } else if (!long_sent_) {
      if (immediate_click) {
        pending_click_ = false;
        return Gesture::Click;
      }
      if (pending_click_ && now - released_ <= 350) {
        pending_click_ = false;
        return Gesture::DoubleClick;
      }
      pending_click_ = true;
      released_ = now;
    }
  }
  if (down_ && !long_sent_ && now - pressed_ >= 2000) {
    long_sent_ = true;
    pending_click_ = false;
    return Gesture::LongPress;
  }
  if (!down_ && pending_click_ && now - released_ > 350) {
    pending_click_ = false;
    return Gesture::Click;
  }
  return Gesture::None;
}
static std::string normalized_authority(std::string host, bool secure) {
  for (auto &c : host)
    if (c >= 'A' && c <= 'Z')
      c += 'a' - 'A';
  const std::string port = secure ? ":443" : ":80";
  if (host.size() > port.size() && host.compare(host.size() - port.size(), port.size(), port) == 0)
    host.resize(host.size() - port.size());
  return host;
}
bool network_host_allowed(std::string host, const std::string &address, bool secure) {
  host = normalized_authority(host, secure);
  return !address.empty() && (host == address || host == "note4.local");
}
std::string network_request_error(const std::string &host,
                                  const std::string &origin,
                                  const std::string &address, bool secure) {
  if (!network_host_allowed(host, address, secure))
    return "host_rejected";
  if (origin.empty())
    return {};
  // Compare serialized HTTP origins with default ports and DNS case normalized.
  // Opaque/null origins and foreign sites remain rejected.
  const std::string scheme = secure ? "https://" : "http://";
  if (origin.compare(0, scheme.size(), scheme) != 0 ||
      normalized_authority(origin.substr(scheme.size()), secure) != normalized_authority(host, secure))
    return "origin_rejected";
  return {};
}
void NetworkJoin::start(uint64_t now) {
  ready = failed = false;
  attempts = 0;
  deadline = now + 30000;
  retry_at = now;
  pending = true;
}
void NetworkJoin::connected() {
  ready = true;
  failed = pending = false;
}
void NetworkJoin::disconnected(uint64_t now) {
  if (failed)
    return;
  if (ready)
    start(now);
  ready = false;
  if (attempts >= 3) {
    failed = true;
    pending = false;
  } else {
    pending = true;
    retry_at = now + 1000;
  }
}
bool NetworkJoin::poll(uint64_t now) {
  if (ready || failed)
    return false;
  if (now >= deadline) {
    failed = true;
    pending = false;
    return false;
  }
  if (!pending || now < retry_at)
    return false;
  pending = false;
  ++attempts;
  return true;
}
DirtyRect dirty_rect(const std::vector<uint8_t> &before,
                     const std::vector<uint8_t> &after) {
  if (before.size() != 15000 || after.size() != 15000)
    return {0, 0, 400, 300};
  int left = 50, right = -1, top = 300, bottom = -1;
  for (size_t i = 0; i < after.size(); ++i) {
    if (before[i] == after[i])
      continue;
    left = std::min(left, int(i % 50));
    right = std::max(right, int(i % 50));
    top = std::min(top, int(i / 50));
    bottom = std::max(bottom, int(i / 50));
  }
  if (right < left)
    return {};
  return {left * 8, top, (right - left + 1) * 8, bottom - top + 1};
}
uint32_t crc32(const uint8_t *data, size_t size) {
  uint32_t c = 0xffffffff;
  for (size_t i = 0; i < size; ++i) {
    c ^= data[i];
    for (int b = 0; b < 8; ++b)
      c = (c >> 1) ^ (0xedb88320U & (0U - (c & 1)));
  }
  return ~c;
}
bool Transfer::begin(size_t size, uint32_t crc) {
  clear();
  if (!size || size > max_bytes)
    return false;
  expected_ = size;
  crc_ = crc;
  bytes_.reserve(size);
  return true;
}
bool Transfer::append(size_t offset, const uint8_t *data, size_t size) {
  if (!expected_ || !data || size > expected_ || offset > expected_ - size)
    return false;
  if (offset < bytes_.size())
    return offset + size <= bytes_.size() &&
           !memcmp(bytes_.data() + offset, data, size);
  if (offset != bytes_.size())
    return false;
  bytes_.insert(bytes_.end(), data, data + size);
  return true;
}
bool Transfer::complete() const {
  return expected_ && bytes_.size() == expected_ &&
         crc32(bytes_.data(), bytes_.size()) == crc_;
}
void Transfer::clear() {
  std::vector<uint8_t>().swap(bytes_);
  expected_ = 0;
  crc_ = 0;
}
} // namespace note4
