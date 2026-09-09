#include "esp_littlefs.h"
#include "esp_random.h"
#include "manager.h"
#include "mbedtls/base64.h"
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

#ifndef NOTE4_DATA_DIR
#define NOTE4_DATA_DIR "/data"
#endif

namespace manager {
std::string dump(const cJSON *j) {
  char *s = cJSON_PrintUnformatted(j);
  if (!s)
    return {};
  std::string result(s);
  cJSON_free(s);
  return result;
}
std::string token_hex(size_t bytes) {
  std::string out;
  out.reserve(bytes * 2);
  const char *digits = "0123456789abcdef";
  for (size_t i = 0; i < bytes; ++i) {
    uint8_t b = esp_random();
    out += digits[b >> 4];
    out += digits[b & 15];
  }
  return out;
}
std::string b64(const std::vector<uint8_t> &data) {
  std::string out((data.size() + 2) / 3 * 4 + 1, '\0');
  size_t length = 0;
  if (mbedtls_base64_encode((unsigned char *)out.data(), out.size(), &length,
                            data.data(), data.size()))
    return {};
  out.resize(length);
  return out;
}
std::vector<uint8_t> unb64(const std::string &text) {
  if (text.size() > 1400000)
    return {};
  std::vector<uint8_t> data(text.size() / 4 * 3 + 4);
  size_t length = 0;
  if (mbedtls_base64_decode(data.data(), data.size(), &length,
                            (const unsigned char *)text.data(), text.size()))
    return {};
  data.resize(length);
  return data;
}
static bool integer(const cJSON *j, const char *key, int low, int high) {
  auto v = field(j, key);
  return cJSON_IsNumber(v) && std::isfinite(v->valuedouble) &&
         v->valuedouble == v->valueint && v->valueint >= low &&
         v->valueint <= high;
}
static bool valid_refresh(const cJSON *s) {
  if(!cJSON_IsObject(s) || !integer(s,"intervalSeconds",0,86400) || (number(s,"intervalSeconds")>0 && number(s,"intervalSeconds")<60) || !integer(s,"triggerMask",0,31) || !cJSON_IsBool(field(s,"quietEnabled")) || !integer(s,"quietStart",0,1439) || !integer(s,"quietEnd",0,1439)) return false;
  const auto daily=field(s,"dailyMinutes");if(!cJSON_IsArray(daily)||cJSON_GetArraySize(daily)>24)return false;
  cJSON *v;cJSON_ArrayForEach(v,daily)if(!cJSON_IsNumber(v)||v->valuedouble!=v->valueint||v->valueint<0||v->valueint>=1440)return false;
  return true;
}
static bool id_ok(const std::string &id) {
  return !id.empty() && id.size() <= 64 &&
         std::all_of(id.begin(), id.end(), [](char c) {
           return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '-' || c == '_';
         });
}
bool validate_state(const cJSON *root, std::string &error) {
  auto reject = [&](const char *why) {
    error = why;
    return false;
  };
  if (!cJSON_IsObject(root) || !integer(root, "schema", 1, 1))
    return reject("unsupported_schema");
  auto cards = field(root, "cards");
  if (!cJSON_IsArray(cards) || cJSON_GetArraySize(cards) > 8)
    return reject("max_8_cards");
  std::set<std::string> ids;
  cJSON *card;
  cJSON_ArrayForEach(card, cards) {
    auto id = str(card, "id");
    if (!id_ok(id) || !ids.insert(id).second || str(card, "name").empty() ||
        str(card, "name").size() > 120)
      return reject("invalid_card_identity");
    auto mode = str(card, "mode");
    if (mode != "bw" && mode != "gray")
      return reject("invalid_display_mode");
    if (!integer(card, "threshold", 1, 254) ||
        !cJSON_IsBool(field(card, "dither")))
      return reject("invalid_image_settings");
    auto frame = unb64(str(card, "frame"));
    if (frame.size() != (mode == "bw" ? 15000U : 60000U))
      return reject("invalid_frame_length");
    auto items = field(card, "items");
    if (!cJSON_IsArray(items) || cJSON_GetArraySize(items) > 32)
      return reject("max_32_items");
    std::set<std::string> item_ids;
    if(field(card,"refresh") && !valid_refresh(field(card,"refresh"))) return reject("invalid_card_refresh");
    int clocks = 0;
    cJSON *item;
    cJSON_ArrayForEach(item, items) {
      std::string type = str(item, "type");
      if (type != "text" && type != "phone" && type != "qr" &&
          type != "image" && type != "line" && type != "rect" &&
          type != "clock")
        return reject("invalid_item_type");
      if (!id_ok(str(item, "id")) || !item_ids.insert(str(item, "id")).second)
        return reject("invalid_item_id");
      if (!integer(item, "x", 0, 399) || !integer(item, "y", 0, 299) ||
          !integer(item, "w", 1, 400) || !integer(item, "h", 1, 300))
        return reject("invalid_item_bounds");
      if (number(item, "x") + number(item, "w") > 400 ||
          number(item, "y") + number(item, "h") > 300)
        return reject("item_outside_canvas");
      if (field(item, "autoFit") && (type != "phone" || !cJSON_IsBool(field(item, "autoFit")))) return reject("invalid_phone_fit");
      if (field(item, "fontSize") && !integer(item, "fontSize", 8, 100))
        return reject("invalid_font_size");
      if (field(item, "text") && !cJSON_IsString(field(item, "text")))
        return reject("invalid_text");
      if(field(item,"font") && str(item,"font")!="unifont" && str(item,"font")!="fusion") return reject("invalid_font");
      if(field(item,"clockStyle") && str(item,"clockStyle")!="digital" && str(item,"clockStyle")!="analog") return reject("invalid_clock_style");
      for (auto key : {"bold", "fill", "hour12", "showDate", "showWeekday"})
        if (field(item, key) && !cJSON_IsBool(field(item, key)))
          return reject("invalid_item_style");
      if (str(item, "text").size() > 2048 || str(item, "src").size() > 180000)
        return reject("item_too_large");
      if (field(item, "phoneId")) {
        if (type != "qr" || !cJSON_IsString(field(item, "phoneId"))) return reject("invalid_phone_link");
        cJSON *phone = nullptr, *candidate;
        cJSON_ArrayForEach(candidate, items)
          if (str(candidate, "id") == str(item, "phoneId") && str(candidate, "type") == "phone") phone = candidate;
        if (!phone) return reject("missing_linked_phone");
        std::string digits;
        for (char ch : str(phone, "text")) if (std::string(" \t\r\n()-").find(ch) == std::string::npos) digits += ch;
        if (!digits.empty() && digits[0] == '+') digits.erase(0,1);
        if (digits.size() < 3 || digits.size() > 20 ||
            !std::all_of(digits.begin(), digits.end(), [](char ch) { return ch >= '0' && ch <= '9'; }))
          return reject("invalid_linked_phone");
      }
      if (type == "image" &&
          str(item, "src").rfind("data:image/png;base64,", 0) != 0 &&
          str(item, "src").rfind("data:image/jpeg;base64,", 0) != 0)
        return reject("embedded_image_required");
      if (type == "clock") {
        if (++clocks > 1 || mode != "bw")
          return reject("one_bw_clock_only");
        auto format = str(item, "format");
        if (format != "time" && format != "date" && format != "datetime" &&
            format != "parked" && format != "updated" && format != "weekday" && format != "elapsed")
          return reject("invalid_clock_format");
      }
    }
  }
  if (!ids.empty() && !ids.count(str(root, "activeId")))
    return reject("missing_active_card");
  if (ids.empty() && !str(root, "activeId").empty())
    return reject("invalid_active_card");
  auto s = field(root, "settings");
  if (!cJSON_IsObject(s) || !integer(s, "intervalSeconds", 0, 86400) ||
      (number(s, "intervalSeconds") > 0 && number(s, "intervalSeconds") < 60) ||
      !integer(s, "timezoneMinutes", -720, 840) ||
      !integer(s, "triggerMask", 0, 31) || !integer(s, "quietStart", 0, 1439) ||
      !integer(s, "quietEnd", 0, 1439) || !integer(s, "volume", 0, 100))
    return reject("invalid_settings");
  for (auto key : {"quietEnabled", "poweredManagement", "muted"})
    if (!cJSON_IsBool(field(s, key)))
      return reject("invalid_settings_type");
  auto daily = field(s, "dailyMinutes");
  if (!cJSON_IsArray(daily) || cJSON_GetArraySize(daily) > 24)
    return reject("invalid_daily_schedule");
  cJSON *time;
  cJSON_ArrayForEach(
      time,
      daily) if (!cJSON_IsNumber(time) || time->valuedouble != time->valueint ||
                 time->valueint < 0 ||
                 time->valueint >= 1440) return reject("invalid_daily_time");
  auto keys = field(s, "buttons");
  if (!cJSON_IsObject(keys) || cJSON_GetArraySize(keys) != 8)
    return reject("missing_buttons");
  const std::set<std::string> actions = {"none",  "previous", "next", "refresh",
                                         "clear", "manage",   "sleep"};
  for (const char *name : {"up.click", "up.double", "up.long", "down.click",
                           "down.double", "down.long", "ok.click", "ok.double"})
    if (!actions.count(str(keys, name)))
      return reject("invalid_button_action");
  if (field(keys, "ok.long"))
    return reject("reserved_menu_button");
  return true;
}
static Json defaults() {
  return Json(cJSON_Parse(
      R"({"schema":1,"revision":0,"activeId":"","cards":[],"settings":{"intervalSeconds":0,"dailyMinutes":[],"triggerMask":7,"quietEnabled":false,"quietStart":1320,"quietEnd":420,"timezoneMinutes":480,"poweredManagement":false,"volume":40,"muted":true,"buttons":{"up.click":"previous","up.double":"none","up.long":"manage","down.click":"next","down.double":"none","down.long":"sleep","ok.click":"refresh","ok.double":"clear"}}})"));
}
static std::string read_file(const char *name) {
  FILE *f = fopen(name, "rb");
  if (!f)
    return {};
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  rewind(f);
  if (n <= 0 || n > 1024 * 1024 + 32) {
    fclose(f);
    return {};
  }
  std::string text(n, '\0');
  bool ok = fread(text.data(), 1, n, f) == size_t(n);
  fclose(f);
  return ok ? text : std::string();
}
static Json load(const char *path) {
  auto bytes = read_file(path);
  if (bytes.size() < 9)
    return {};
  unsigned checksum = 0;
  if (sscanf(bytes.substr(0, 8).c_str(), "%x", &checksum) != 1 ||
      bytes[8] != '\n')
    return {};
  std::string data = bytes.substr(9);
  if (note4::crc32((const uint8_t *)data.data(), data.size()) != checksum)
    return {};
  Json json(cJSON_ParseWithLength(data.data(), data.size()));
  std::string error;
  if (!validate_state(json.get(), error))
    return {};
  return json;
}
bool Store::init() {
  current_valid_ = false;
  esp_vfs_littlefs_conf_t conf = {};
  conf.base_path = NOTE4_DATA_DIR;
  conf.partition_label = "storage";
  conf.format_if_mount_failed = false;
  esp_err_t result = esp_vfs_littlefs_register(&conf);
  if (result != ESP_OK) {
    healthy = false;
    state_ = defaults();
    return false;
  }
  healthy = true;
  state_ = load(NOTE4_DATA_DIR "/state");
  current_valid_ = bool(state_);
  if (!state_)
    state_ = load(NOTE4_DATA_DIR "/previous");
  if (!state_) {
    struct stat st;
    if (stat(NOTE4_DATA_DIR "/state", &st) == 0 ||
        stat(NOTE4_DATA_DIR "/previous", &st) == 0)
      healthy = false;
    state_ = defaults();
  }
  return healthy;
}
bool Store::persist(const std::string &json, std::string &error) {
  if (!healthy) {
    error = "storage_recovery_required";
    return false;
  }
  size_t total = 0, used = 0;
  if (esp_littlefs_info("storage", &total, &used) != ESP_OK ||
      json.size() + 65536 > total - used) {
    error = "storage_full";
    return false;
  }
  FILE *f = fopen(NOTE4_DATA_DIR "/staged", "wb");
  if (!f) {
    error = "storage_open_failed";
    return false;
  }
  uint32_t crc = note4::crc32((const uint8_t *)json.data(), json.size());
  bool ok = fprintf(f, "%08x\n", unsigned(crc)) == 9 &&
            fwrite(json.data(), 1, json.size(), f) == json.size();
  if (fflush(f) || fsync(fileno(f)))
    ok = false;
  if (fclose(f))
    ok = false;
  if (!ok) {
    error = "storage_write_failed";
    return false;
  }
  // A prior valid generation survives an interruption between either rename.
  if (current_valid_ &&
      rename(NOTE4_DATA_DIR "/state", NOTE4_DATA_DIR "/previous") != 0) {
    error = "storage_rotate_failed";
    return false;
  }
  current_valid_ = false;
  if (rename(NOTE4_DATA_DIR "/staged", NOTE4_DATA_DIR "/state")) {
    error = "storage_commit_failed";
    return false;
  }
  current_valid_ = true;
  return true;
}
bool Store::commit(cJSON *candidate, int expected, std::string &error) {
  if (expected != number(state_.get(), "revision")) {
    error = "revision_conflict";
    return false;
  }
  if (!validate_state(candidate, error))
    return false;
  Json copy(cJSON_Duplicate(candidate, true));
  cJSON_DeleteItemFromObjectCaseSensitive(copy.get(), "revision");
  cJSON_AddNumberToObject(copy.get(), "revision", expected + 1);
  auto data = dump(copy.get());
  if (data.size() > 768 * 1024) {
    error = "document_too_large";
    return false;
  }
  if (!persist(data, error))
    return false;
  state_ = std::move(copy);
  return true;
}
bool Store::reset(std::string &error) {
  // Only called after physical confirmation, never automatically on mount
  // failure.
  if (!healthy) {
    esp_vfs_littlefs_unregister("storage");
    if (esp_littlefs_format("storage") != ESP_OK) {
      error = "format_failed";
      return false;
    }
    if (!init()) {
      error = "mount_failed";
      return false;
    }
  }
  auto d = defaults();
  return commit(d.get(), number(state_.get(), "revision"), error);
}
note4::Policy policy(const cJSON *settings, bool clock, const cJSON *card) {
  const cJSON *s=field(card,"refresh");
  if(!s) s=settings;
  note4::Policy p;
  p.interval_s = number(s, "intervalSeconds");
  p.triggers = number(s, "triggerMask", 7);
  p.quiet_enabled = boolean(s, "quietEnabled");
  p.quiet_start = number(s, "quietStart", 1320);
  p.quiet_end = number(s, "quietEnd", 420);
  p.timezone_minutes = number(settings, "timezoneMinutes", 480);
  p.has_clock = clock && (p.triggers & note4::Clock);
  cJSON *t;
  cJSON_ArrayForEach(t, field(s, "dailyMinutes"))
      p.daily_minutes.push_back(t->valueint);
  return p;
}
} // namespace manager
