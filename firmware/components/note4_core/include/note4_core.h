#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace note4 {
enum class State { Boot, Display, Menu, Management, Refreshing, Sleeping, Off };
enum Trigger : uint32_t {
  Button = 1,
  Saved = 2,
  Client = 4,
  Charge = 8,
  Clock = 16,
  Interval = 32,
  Daily = 64
};
struct Policy {
  uint32_t interval_s = 0;
  std::vector<int> daily_minutes;
  uint32_t triggers = Button | Saved | Client;
  bool quiet_enabled = false;
  int quiet_start = 22 * 60, quiet_end = 7 * 60;
  int timezone_minutes = 480;
  bool has_clock = false;
};
bool quiet_at(const Policy &, int64_t epoch);
// Earliest future scheduled event. Epoch <=0 means wall time is not trusted.
int64_t next_due(const Policy &, int64_t epoch, int64_t last_interval);
class Lifecycle {
public:
  State state = State::Boot;
  uint32_t pending = 0;
  unsigned busy = 0;
  uint64_t last_activity_ms = 0;
  bool powered_management = false;
  void activity(uint64_t now) { last_activity_ms = now; }
  void request(uint32_t reason) { pending |= reason; }
  bool can_sleep(uint64_t now, bool external_power) const;
  uint32_t take_refresh();
};

enum class Gesture { None, Click, DoubleClick, LongPress };
// Debounced physical level, with wake press suppression and delayed single
// click.
class ButtonTracker {
public:
  explicit ButtonTracker(bool initially_down = false)
      : armed_(!initially_down), down_(initially_down) {}
  Gesture update(bool down, uint64_t now, bool immediate_click = false);

private:
  bool armed_, down_, long_sent_ = false, pending_click_ = false;
  uint64_t pressed_ = 0, released_ = 0;
};
// Only a DOWN-caused wake may recognize the already-held wake press.
// Other wake keys keep the standard release-before-gesture suppression.
class WakeStatusHold {
public:
  WakeStatusHold(bool enabled, uint64_t start): enabled_(enabled), start_(start) {}
  bool update(bool down, uint64_t now) {
    if (!enabled_) return false;
    if (!down) { enabled_=false; return false; }
    if (now>=start_ && now-start_>=2000) {enabled_=false;return true;}
    return false;
  }
private:
  bool enabled_;
  uint64_t start_;
};
bool network_host_allowed(std::string host, const std::string &address, bool secure = false);
std::string network_request_error(const std::string &host, const std::string &origin,
                                  const std::string &address, bool secure = false);
// One bounded join/recovery attempt: three association tries, at most 30
// seconds.
class NetworkJoin {
public:
  void start(uint64_t now);
  void connected();
  void disconnected(uint64_t now);
  bool poll(uint64_t now); // true means issue one esp_wifi_connect
  bool ready = false, failed = false;
  unsigned attempts = 0;

private:
  uint64_t deadline = 0, retry_at = 0;
  bool pending = false;
};
struct DirtyRect {
  int x = 0, y = 0, width = 0, height = 0;
};
// Fixed NOTE4 400x300 B/W frame; byte-aligned bounding box of changed pixels.
DirtyRect dirty_rect(const std::vector<uint8_t> &before,
                     const std::vector<uint8_t> &after);
uint32_t crc32(const uint8_t *, size_t);
class Transfer {
public:
  static constexpr size_t max_bytes = 1024 * 1024;
  bool begin(size_t size, uint32_t crc);
  bool append(size_t offset, const uint8_t *data, size_t size);
  bool complete() const;
  void clear();
  const std::vector<uint8_t> &bytes() const { return bytes_; }

private:
  std::vector<uint8_t> bytes_;
  size_t expected_ = 0;
  uint32_t crc_ = 0;
};
} // namespace note4
