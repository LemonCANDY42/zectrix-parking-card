#include "audio_codec.h"
#include "driver/rtc_io.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_random.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "manager.h"
#include "network_profiles.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "qrcode.h"
#include "rtc_pcf8563.h"
#include "zectrix_board.h"
#include "zectrix_board_config.h"
#include "zectrix_canvas.h"
#include "zectrix_epd.h"
#include "zectrix_nfc.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <ctime>
#include <deque>
#include <mutex>
#include <sys/time.h>

namespace manager {
static Store store;
static ZectrixBoard board;
static zectrix_epd_handle_t epd = nullptr;
static std::unique_ptr<ZectrixCanvas> canvas_buffer, clock_buffer;
static note4::Lifecycle lifecycle;
static std::atomic<bool> open{false};
static std::mutex admission;
static bool close_pending = false;
static std::atomic<unsigned> transfers{0};
static std::atomic<uint64_t> transport_touch{0};
static std::atomic<uint32_t> passkey{0};
static nvs_handle_t auth_nvs;
static std::string admin_token, ap_password, access_code, last_error;
static NetworkProfiles profiles;
static bool profiles_healthy = true, network_menu = false;
static int selected_network = 0;
static std::string shown_network;
static std::string claim_id;
static bool claim_approved = false, reset_confirm = false, force_full = false,
            shutdown_pending = false, sleep_pending = false;
static uint64_t claim_expiry = 0;
static int selected_menu = 0, displayed_revision = -1, partial_count = 0;
static std::vector<uint8_t> last_frame;
static bool bw_base = false;
static const char *menu_entries[] = {
    "Bluetooth management",   "Wi-Fi + Web management",
    "Return to card",         "Sleep now",
    "Power off (keep image)", "Clear ghosting",
    "Hardware checks",        "Reset manager data"};
static constexpr int menu_count = 8;
static constexpr const char *tag = "note4";
RTC_DATA_ATTR static uint32_t visible_crc = 0;
RTC_DATA_ATTR static bool visible_card = false;
RTC_DATA_ATTR static int64_t next_wake = 0, last_interval = 0, last_updated = 0,
                             parked_at = 0;
struct Request {
  std::string body, result;
  bool ble;
  SemaphoreHandle_t done;
};
static QueueHandle_t requests;
static uint64_t millis() { return esp_timer_get_time() / 1000; }
static int64_t epoch() {
  auto t = time(nullptr);
  return t > 1700000000 ? t : 0;
}
bool management_open() { return open.load(); }
void transport_activity() { transport_touch = millis(); }
bool begin_transfer() {
  std::lock_guard<std::mutex> lock(admission);
  if (!open)
    return false;
  transfers.fetch_add(1);
  return true;
}
void end_transfer() { transfers.fetch_sub(1); }
void pairing_code(uint32_t code) {
  passkey = code;
  transport_activity();
}
std::string rpc(std::string body, bool ble) {
  if (!requests || !begin_transfer())
    return R"({"ok":false,"error":"management_closed"})";
  struct Guard {
    ~Guard() { end_transfer(); }
  } guard;
  Request request{std::move(body), {}, ble, xSemaphoreCreateBinary()};
  if (!request.done)
    return R"({"ok":false,"error":"out_of_memory"})";
  Request *ptr = &request;
  if (xQueueSend(requests, &ptr, pdMS_TO_TICKS(1000)) != pdTRUE) {
    vSemaphoreDelete(request.done);
    return R"({"ok":false,"error":"busy"})";
  }
  // The queue owns access to this stack request until completion. Never timeout
  // and free it early.
  xSemaphoreTake(request.done, portMAX_DELAY);
  vSemaphoreDelete(request.done);
  return request.result;
}
static std::string nvs_string(const char *key) {
  size_t size = 0;
  if (nvs_get_str(auth_nvs, key, nullptr, &size) != ESP_OK || !size)
    return {};
  std::string value(size, '\0');
  nvs_get_str(auth_nvs, key, value.data(), &size);
  value.resize(size - 1);
  return value;
}
static void nvs_save(const char *key, const std::string &value) {
  ESP_ERROR_CHECK(nvs_set_str(auth_nvs, key, value.c_str()));
  ESP_ERROR_CHECK(nvs_commit(auth_nvs));
}
static cJSON *settings() { return field(store.state(), "settings"); }
static cJSON *current_card() {
  auto id = str(store.state(), "activeId");
  cJSON *c;
  cJSON_ArrayForEach(c, field(store.state(), "cards")) if (str(c, "id") ==
                                                           id) return c;
  return nullptr;
}
static cJSON *current_clock() {
  cJSON *i;
  cJSON_ArrayForEach(i, field(current_card(), "items")) if (str(i, "type") ==
                                                            "clock") return i;
  return nullptr;
}
static note4::Policy current_policy() {
  auto clock = current_clock();
  auto kind = str(clock, "format");
  return policy(settings(), clock && (kind == "time" || kind == "date" ||
                                      kind == "datetime"));
}
static void recalculate() {
  next_wake = note4::next_due(current_policy(), epoch(), last_interval);
}
// One owner for every rendered surface: cards, menu, pairing and diagnostics.
// Driver shadow is valid only while powered following successful B/W full
// refresh.
static bool present_frame(std::vector<uint8_t> frame, bool gray, bool force,
                          bool card_surface) {
  const uint32_t crc = note4::crc32(frame.data(), frame.size());
  const bool unchanged = last_frame == frame && !last_frame.empty();
  if (!force && unchanged) {
    visible_card = card_surface;
    if (card_surface)
      displayed_revision = number(store.state(), "revision");
    return true;
  }
  const auto prior = lifecycle.state;
  lifecycle.state = note4::State::Refreshing;
  const auto start = millis();
  esp_err_t result = zectrix_epd_power_on(epd);
  const char *kind = gray ? "gray" : "full";
  note4::DirtyRect dirty{0, 0, 400, 300};
  if (result == ESP_OK) {
    if (gray) {
      result = zectrix_epd_refresh_full_4bpp(epd, frame.data(), frame.size());
      bw_base = false;
      partial_count = 0;
    } else if (!force && bw_base && partial_count < 8 &&
               last_frame.size() == frame.size()) {
      dirty = note4::dirty_rect(last_frame, frame);
      if (dirty.width) {
        kind = "partial";
        std::vector<uint8_t> pixels;
        pixels.reserve(dirty.width / 8 * dirty.height);
        for (int y = dirty.y; y < dirty.y + dirty.height; ++y) {
          const auto begin = frame.begin() + y * 50 + dirty.x / 8;
          pixels.insert(pixels.end(), begin, begin + dirty.width / 8);
        }
        zectrix_epd_rect_t rect{dirty.x, dirty.y, dirty.width, dirty.height};
        result = zectrix_epd_refresh_partial_1bpp(epd, &rect, pixels.data(),
                                                  pixels.size());
        if (result == ESP_OK)
          ++partial_count;
      }
    } else {
      result = zectrix_epd_refresh_full_1bpp(epd, frame.data(), frame.size());
      bw_base = result == ESP_OK;
      partial_count = 0;
    }
  }
  ESP_LOGI(tag, "display %s area=%dx%d elapsed=%llu ms result=%s", kind,
           dirty.width, dirty.height, (unsigned long long)(millis() - start),
           esp_err_to_name(result));
  if (result == ESP_OK) {
    last_frame = std::move(frame);
    visible_crc = crc;
    visible_card = card_surface;
    if (card_surface)
      displayed_revision = number(store.state(), "revision");
    last_error.clear();
  } else {
    bw_base = false;
    last_frame.clear();
    visible_card = false;
    last_error = "display_failed";
  }
  lifecycle.state = prior;
  return result == ESP_OK;
}
static void render_text(const std::vector<std::string> &lines) {
  auto &canvas = *canvas_buffer;
  canvas.Clear();
  canvas.Text(16, 14, "NOTE4 / MANAGER", 2);
  canvas.Line(16, 51, 384, 51);
  int y = 66;
  for (const auto &line : lines) {
    canvas.Text(16, y, line.c_str());
    y += 24;
    if (y > 280)
      break;
  }
  present_frame(
      std::vector<uint8_t>(canvas.data(), canvas.data() + canvas.size()), false,
      false, false);
}
static void draw_menu() {
  std::vector<std::string> lines;
  if (network_menu) {
    const char *entries[] = {"Device hotspot", "Mobile Wi-Fi (U60 Pro)",
                             "Home Wi-Fi (Xiaomi)", "Back"};
    for (int i = 0; i < 4; ++i)
      lines.push_back(std::string(i == selected_network ? "> " : "  ") +
                      entries[i]);
    lines.push_back("Router Wi-Fi must use 2.4 GHz");
    lines.push_back("Profiles: configure from Web");
  } else {
    for (int i = 0; i < menu_count; ++i)
      lines.push_back(std::string(i == selected_menu ? "> " : "  ") +
                      menu_entries[i]);
    if (!store.healthy)
      lines.push_back("Storage needs initialization");
  }
  render_text(lines);
}
static void draw_access_qr(esp_qrcode_handle_t qr) {
  auto &canvas = *canvas_buffer;
  const int size = esp_qrcode_get_size(qr);
  const int scale = 116 / (size + 8);
  if (scale < 2)
    return;
  const int left = 268 + (116 - (size + 8) * scale) / 2;
  canvas.FillRect(268, 158, 116, 116, false);
  for (int y = 0; y < size; ++y)
    for (int x = 0; x < size; ++x)
      if (esp_qrcode_get_module(qr, x, y))
        canvas.FillRect(left + (x + 4) * scale, 158 + (y + 4) * scale, scale,
                        scale, true);
}
static void draw_management() {
  auto net = network_status();
  shown_network = dump(net.get());
  auto &canvas = *canvas_buffer;
  canvas.Clear();
  canvas.Text(16, 14, "NOTE4 / MANAGER", 2);
  canvas.Line(16, 51, 384, 51);
  const auto mode = str(net.get(), "mode"), state = str(net.get(), "state");
  const std::string title = mode == "hotspot"  ? "Device hotspot"
                            : mode == "mobile" ? "Mobile Wi-Fi / U60 Pro"
                            : mode == "home"   ? "Home Wi-Fi / Xiaomi"
                                               : "Bluetooth management";
  canvas.Text(16, 62, title.c_str());
  canvas.Text(16, 86,
              (mode == "off" ? "Wi-Fi available from menu" : "Status: " + state)
                  .c_str());
  std::string name = str(net.get(), "ssid");
  if (name.size() > 38)
    name = name.substr(0, 35) + "...";
  canvas.Text(16, 110, name.c_str());
  const auto address = str(net.get(), "address");
  if (!address.empty()) {
    const auto url = "http://" + address;
    canvas.Text(16, 134, url.c_str());
    auto config = ESP_QRCODE_CONFIG_DEFAULT();
    config.display_func = draw_access_qr;
    config.max_qrcode_version = 3;
    esp_qrcode_generate(&config, url.c_str());
  } else if (state == "failed")
    canvas.Text(16, 134, "Hold OK: choose hotspot");
  canvas.Text(16, 160, ("Access code: " + access_code).c_str());
  if (mode == "hotspot") {
    canvas.Text(16, 184, "Wi-Fi key:");
    canvas.Text(16, 208, ap_password.c_str());
  } else if (!str(net.get(), "error").empty()) {
    canvas.Text(16, 184, str(net.get(), "error").c_str());
  } else if (!last_error.empty()) {
    canvas.Text(16, 184, last_error.c_str());
  } else if (boolean(net.get(), "mdns"))
    canvas.Text(16, 184, "http://note4.local");
  if (passkey.load())
    canvas.Text(16, 234,
                ("BLE PIN: " + std::to_string(passkey.load())).c_str());
  else
    canvas.Text(16, 234, "OK hold: menu");
  canvas.Text(16, 280,
              lifecycle.powered_management ? "Idle 5 min / powered: stay open"
                                           : "Closes after 5 min idle");
  present_frame(
      std::vector<uint8_t>(canvas.data(), canvas.data() + canvas.size()), false,
      false, false);
}
static void begin_management(NetworkMode requested) {
  close_pending = false;
  network_menu = false;
  lifecycle.state = note4::State::Management;
  lifecycle.activity(millis());
  open = true;
  access_code = std::to_string(100000 + esp_random() % 900000);
  passkey = 0;
  claim_id.clear();
  claim_approved = false;
  ble_start();
  if (requested != NetworkMode::Off) {
    const auto &profile =
        requested == NetworkMode::Mobile ? profiles.mobile : profiles.home;
    last_error =
        network_start(requested, profile.ssid, profile.password, ap_password);
  } else
    last_error.clear();
  draw_management();
}
static bool close_management() {
  {
    std::lock_guard<std::mutex> lock(admission);
    if (transfers.load())
      return false;
    open = false;
  }
  ble_stop();
  network_stop();
  claim_id.clear();
  claim_approved = false;
  access_code.clear();
  passkey = 0;
  close_pending = false;
  return true;
}
static std::string clock_text(cJSON *item) {
  auto kind = str(item, "format", "time");
  int64_t now = epoch();
  if (kind == "parked")
    now = parked_at;
  if (kind == "updated")
    now = last_updated;
  if (!now)
    return "--:--";
  time_t local = now + number(settings(), "timezoneMinutes", 480) * 60;
  tm value = {};
  gmtime_r(&local, &value);
  char buf[40];
  strftime(buf, sizeof(buf),
           kind == "date"       ? "%Y-%m-%d"
           : kind == "datetime" ? "%m-%d %H:%M"
                                : "%H:%M",
           &value);
  return buf;
}
static void refresh_card(bool force) {
  auto card = current_card();
  if (!card) {
    render_text(
        {"No cards yet", "Hold OK for menu", "Open management to add a card"});
    return;
  }
  auto frame = unb64(str(card, "frame"));
  bool gray = str(card, "mode") == "gray";
  if (auto clock = current_clock(); clock && !gray) {
    auto &canvas = *canvas_buffer;
    memcpy(canvas.data(), frame.data(), frame.size());
    int x = number(clock, "x"), y = number(clock, "y"), w = number(clock, "w"),
        h = number(clock, "h");
    canvas.FillRect(x, y, w, h, false);
    // Clock uses a bounded raster overlay, clipped to its reserved rectangle.
    auto &overlay = *clock_buffer;
    overlay.Clear();
    overlay.Text(0, 0, clock_text(clock).c_str(),
                 number(clock, "fontSize", 16) >= 30 ? 2 : 1);
    for (int dy = 0; dy < h; ++dy)
      for (int dx = 0; dx < w; ++dx) {
        bool black = !(overlay.data()[dy * 50 + dx / 8] & (0x80 >> (dx % 8)));
        canvas.Pixel(x + dx, y + dy, black);
      }
    memcpy(frame.data(), canvas.data(), frame.size());
  }
  // A retained unchanged card survives deep sleep; controller RAM does not.
  // Any changed frame after wake still establishes a full B/W base first.
  if (!force && visible_card &&
      note4::crc32(frame.data(), frame.size()) == visible_crc) {
    displayed_revision = number(store.state(), "revision");
    return;
  }
  present_frame(std::move(frame), gray, force, true);
}
static void trigger(uint32_t reason, bool explicit_action = false) {
  auto p = current_policy();
  if (explicit_action ||
      ((p.triggers & reason) && !note4::quiet_at(p, epoch())))
    lifecycle.request(reason);
}
static void select_card(int direction) {
  auto cards = field(store.state(), "cards");
  int count = cJSON_GetArraySize(cards);
  if (!count)
    return;
  int at = 0;
  for (int i = 0; i < count; ++i)
    if (cJSON_GetArrayItem(cards, i) == current_card())
      at = i;
  int target = (at + direction + count) % count;
  Json copy(cJSON_Duplicate(store.state(), true));
  cJSON_ReplaceItemInObjectCaseSensitive(
      copy.get(), "activeId",
      cJSON_CreateString(str(cJSON_GetArrayItem(cards, target), "id").c_str()));
  std::string error;
  if (store.commit(copy.get(), number(store.state(), "revision"), error)) {
    trigger(note4::Button, true);
    recalculate();
  } else
    last_error = error;
}
static Json status_json() {
  Json result(cJSON_CreateObject());
  auto power = board.ReadPowerSnapshot();
  const char *state = lifecycle.state == note4::State::Management ? "management"
                      : lifecycle.state == note4::State::Menu     ? "menu"
                      : lifecycle.state == note4::State::Refreshing
                          ? "refreshing"
                          : "display";
  cJSON_AddStringToObject(result.get(), "state", state);
  cJSON_AddNumberToObject(result.get(), "revision",
                          number(store.state(), "revision"));
  cJSON_AddNumberToObject(result.get(), "displayedRevision",
                          displayed_revision);
  cJSON_AddBoolToObject(result.get(), "cardVisible", visible_card);
  cJSON_AddNumberToObject(result.get(), "batteryMv", power.battery_mv);
  cJSON_AddNumberToObject(result.get(), "batteryPercent",
                          power.battery_percent);
  cJSON_AddBoolToObject(result.get(), "batteryValid", power.battery_valid);
  cJSON_AddBoolToObject(result.get(), "charging", power.charge.charging);
  cJSON_AddBoolToObject(result.get(), "externalPower",
                        power.charge.power_present);
  cJSON_AddBoolToObject(result.get(), "storageHealthy", store.healthy);
  cJSON_AddNumberToObject(result.get(), "epoch", epoch());
  cJSON_AddNumberToObject(result.get(), "nextWake", next_wake);
  cJSON_AddStringToObject(result.get(), "error", last_error.c_str());
  cJSON_AddStringToObject(
      result.get(), "address",
      (network_active() ? network_address() : std::string()).c_str());
  cJSON_AddItemToObject(result.get(), "network", network_status().release());
  cJSON_AddBoolToObject(result.get(), "rtcDetected", board.rtc() != nullptr);
  cJSON_AddBoolToObject(result.get(), "nfcDetected", board.nfc() != nullptr);
  cJSON_AddStringToObject(result.get(), "hardwareAcceptance", "pending");
  return result;
}
static Json diagnostics() {
  Json result(cJSON_CreateObject());
  board.SetPowerLed(true);
  vTaskDelay(pdMS_TO_TICKS(150));
  board.SetPowerLed(false);
  tm t = {};
  bool rtc = board.rtc() && board.rtc()->GetTime(t);
  cJSON_AddBoolToObject(result.get(), "rtcRead", rtc);
  std::array<uint8_t, 7> uid = {};
  bool nfc = board.nfc() && board.nfc()->ReadUid(&uid) == ESP_OK;
  cJSON_AddBoolToObject(result.get(), "nfcRead", nfc);
  if (board.nfc())
    board.nfc()->PowerOff();
  cJSON_AddStringToObject(result.get(), "led", "command_sent_confirm_visually");
  cJSON_AddStringToObject(result.get(), "audio", "not_tested");
  return result;
}
static Json audio_check() {
  Json result(cJSON_CreateObject());
  board.SetAudioPower(true);
  auto audio = board.PrepareAudio();
  if (!audio || !audio->valid()) {
    cJSON_AddStringToObject(result.get(), "error", "audio_unavailable");
    return result;
  }
  audio->SetOutputVolume(
      boolean(settings(), "muted") ? 0 : number(settings(), "volume", 40));
  audio->EnableInput(true);
  audio->EnableOutput(true);
  std::vector<int16_t> wave(1600);
  for (size_t i = 0; i < wave.size(); ++i)
    wave[i] = int16_t(3000 * sin(2 * 3.141592653589793 * 440 * i / 16000));
  audio->OutputData(wave);
  std::vector<int16_t> mic(1600);
  int read = audio->InputData(mic) ? int(mic.size()) : 0;
  double sum = 0;
  for (int i = 0; i < read && i < int(mic.size()); ++i)
    sum += double(mic[i]) * mic[i];
  audio->EnableInput(false);
  audio->EnableOutput(false);
  cJSON_AddNumberToObject(result.get(), "outputSamplesRequested", wave.size());
  cJSON_AddNumberToObject(result.get(), "readSamples", read);
  cJSON_AddNumberToObject(result.get(), "microphoneRms",
                          read > 0 ? sqrt(sum / read) : 0);
  cJSON_AddStringToObject(result.get(), "result",
                          "confirm_sound_and_microphone_on_hardware");
  return result;
}
static std::string reply(cJSON *request, Json data,
                         const std::string &error = {}) {
  Json out(cJSON_CreateObject());
  cJSON_AddNumberToObject(out.get(), "v", 1);
  cJSON_AddStringToObject(out.get(), "id", str(request, "id").c_str());
  cJSON_AddBoolToObject(out.get(), "ok", error.empty());
  if (error.empty())
    cJSON_AddItemToObject(out.get(), "data", data.release());
  else
    cJSON_AddStringToObject(out.get(), "error", error.c_str());
  return dump(out.get());
}
static std::string handle(const std::string &body, bool) {
  Json request(cJSON_ParseWithLength(body.data(), body.size()));
  auto r = request.get();
  auto op = str(r, "op");
  auto payload = field(r, "payload");
  auto fail = [&](const std::string &message) { return reply(r, {}, message); };
  if (!r || number(r, "v") != 1 || str(r, "id").empty() ||
      str(r, "id").size() > 64)
    return fail("invalid_request");
  if (!management_open())
    return fail("management_closed");
  if (op == "claim.begin") {
    if (str(payload, "code") != access_code || access_code.empty())
      return fail("invalid_access_code");
    if (!claim_id.empty() && millis() < claim_expiry)
      return fail("claim_in_progress");
    claim_id = token_hex(16);
    claim_approved = false;
    claim_expiry = millis() + 60000;
    render_text({"Allow this client?", "Press OK to allow",
                 "UP or DOWN to reject", "Expires in 60 seconds"});
    Json data(cJSON_CreateObject());
    cJSON_AddStringToObject(data.get(), "claimId", claim_id.c_str());
    return reply(r, std::move(data));
  }
  if (op == "claim.poll") {
    if (str(payload, "claimId") != claim_id || claim_id.empty() ||
        millis() > claim_expiry)
      return fail("claim_expired");
    Json data(cJSON_CreateObject());
    cJSON_AddBoolToObject(data.get(), "approved", claim_approved);
    if (claim_approved) {
      cJSON_AddStringToObject(data.get(), "token", admin_token.c_str());
      claim_id.clear();
      claim_approved = false;
      draw_management();
    }
    return reply(r, std::move(data));
  }
  if (str(r, "token") != admin_token || admin_token.empty())
    return fail("unauthorized");
  if (op == "capabilities")
    return reply(
        r,
        Json(cJSON_Parse(
            R"({"protocol":1,"model":"NOTE4","width":400,"height":300,"modes":["bw","gray"],"maxCards":8,"maxItems":32,"maxDocumentBytes":786432,"ble":true,"web":true,"ota":false,"audio":"diagnostic","nfc":"diagnostic","upCanWake":false,"hardwareAcceptance":"pending"})")));
  if (op == "state.get")
    return reply(r, Json(cJSON_Duplicate(store.state(), true)));
  if (op == "status" || op == "activity")
    return reply(r, status_json());
  if (op == "state.put") {
    std::string error;
    if (!store.commit(field(payload, "state"),
                      number(payload, "expectedRevision", -1), error))
      return fail(error);
    lifecycle.powered_management = boolean(settings(), "poweredManagement");
    last_updated = epoch();
    if (!parked_at)
      parked_at = epoch();
    trigger(note4::Saved);
    recalculate();
    return reply(r, status_json());
  }
  if (op == "refresh" || op == "clear") {
    force_full = op == "clear";
    trigger(note4::Client, true);
    return reply(r, status_json());
  }
  if (op == "sleep") {
    sleep_pending = true;
    return reply(r, status_json());
  }
  if (op == "time.set") {
    auto v = field(payload, "epoch");
    if (!cJSON_IsNumber(v) || v->valuedouble < 1700000000 ||
        v->valuedouble > 4102444800.0)
      return fail("invalid_time");
    timeval tv = {};
    tv.tv_sec = (time_t)v->valuedouble;
    settimeofday(&tv, nullptr);
    tm utc = {};
    gmtime_r(&tv.tv_sec, &utc);
    if (board.rtc())
      board.rtc()->SetTime(utc);
    last_interval = epoch();
    if (!parked_at)
      parked_at = epoch();
    recalculate();
    trigger(note4::Clock, true);
    return reply(r, status_json());
  }
  if (op == "parking.start") {
    parked_at = epoch();
    trigger(note4::Clock, true);
    return reply(r, status_json());
  }
  if (op == "network.get") {
    auto data = profiles_json(profiles, false);
    cJSON_AddBoolToObject(data.get(), "healthy", profiles_healthy);
    cJSON_AddItemToObject(data.get(), "active", network_status().release());
    return reply(r, std::move(data));
  }
  if (op == "network.configure") {
    if (!profiles_healthy)
      return fail("network_profiles_recovery_required");
    NetworkProfiles candidate;
    std::string error;
    if (!profiles_update(profiles, payload, candidate, error))
      return fail(error);
    auto serialized = dump(profiles_json(candidate, true).get());
    if (nvs_set_str(auth_nvs, "net_profiles", serialized.c_str()) != ESP_OK ||
        nvs_commit(auth_nvs) != ESP_OK) {
      profiles_healthy = false;
      return fail("network_save_failed");
    }
    profiles = std::move(candidate);
    auto data = profiles_json(profiles, false);
    cJSON_AddStringToObject(data.get(), "applies", "next_management_window");
    return reply(r, std::move(data));
  }
  if (op == "diagnostics")
    return reply(r, diagnostics());
  if (op == "audio.test")
    return reply(r, audio_check());
  return fail("unknown_operation");
}
static void action(const std::string &name) {
  if (name == "previous")
    select_card(-1);
  else if (name == "next")
    select_card(1);
  else if (name == "refresh")
    trigger(note4::Button, true);
  else if (name == "clear") {
    force_full = true;
    trigger(note4::Button, true);
  } else if (name == "manage")
    begin_management(NetworkMode::Off);
  else if (name == "sleep")
    sleep_pending = true;
}
static void button(int key, note4::Gesture gesture) {
  if (gesture == note4::Gesture::None)
    return;
  lifecycle.activity(millis());
  if (!claim_id.empty() && !claim_approved) {
    if (key == 2 && gesture == note4::Gesture::Click &&
        millis() < claim_expiry) {
      claim_approved = true;
      render_text({"Client approved", "Return to the app or browser"});
    } else if (key != 2) {
      claim_id.clear();
      draw_management();
    }
    return;
  }
  if (reset_confirm) {
    if (key == 2 && gesture == note4::Gesture::LongPress) {
      std::string error;
      if (store.reset(error)) {
        ble_forget();
        admin_token = token_hex(32);
        nvs_save("token", admin_token);
        profiles = {};
        profiles_healthy = true;
        nvs_save("net_profiles", dump(profiles_json(profiles, true).get()));
        nvs_save("ssid", "");
        nvs_save("wifi_pwd", "");
        parked_at = 0;
        last_updated = 0;
        next_wake = 0;
        visible_card = false;
        last_error.clear();
      } else
        last_error = error;
      reset_confirm = false;
      draw_menu();
    } else if (key != 2) {
      reset_confirm = false;
      draw_menu();
    }
    return;
  }
  if (key == 2 && gesture == note4::Gesture::LongPress) {
    if (lifecycle.state == note4::State::Menu && network_menu) {
      network_menu = false;
      draw_menu();
    } else if (lifecycle.state == note4::State::Menu) {
      lifecycle.state = note4::State::Display;
      refresh_card(false);
    } else {
      close_pending = true;
      lifecycle.state = note4::State::Menu;
      selected_menu = 0;
      network_menu = false;
      draw_menu();
    }
    return;
  }
  if (lifecycle.state == note4::State::Menu) {
    if (gesture != note4::Gesture::Click)
      return;
    if (network_menu) {
      if (key < 2) {
        selected_network = (selected_network + (key == 0 ? -1 : 1) + 4) % 4;
        draw_menu();
      } else if (selected_network == 3) {
        network_menu = false;
        draw_menu();
      } else
        begin_management(selected_network == 0   ? NetworkMode::Hotspot
                         : selected_network == 1 ? NetworkMode::Mobile
                                                 : NetworkMode::Home);
      return;
    }
    if (key < 2) {
      selected_menu =
          (selected_menu + (key == 0 ? -1 : 1) + menu_count) % menu_count;
      draw_menu();
      return;
    }
    switch (selected_menu) {
    case 0:
      begin_management(NetworkMode::Off);
      break;
    case 1:
      network_menu = true;
      selected_network = 0;
      draw_menu();
      break;
    case 2:
      lifecycle.state = note4::State::Display;
      refresh_card(false);
      break;
    case 3:
      sleep_pending = true;
      break;
    case 4:
      shutdown_pending = true;
      break;
    case 5:
      force_full = true;
      trigger(note4::Button, true);
      lifecycle.state = note4::State::Display;
      break;
    case 6: {
      auto result = diagnostics();
      render_text({"Hardware checks",
                   boolean(result.get(), "rtcRead") ? "RTC: detected"
                                                    : "RTC: unavailable",
                   boolean(result.get(), "nfcRead") ? "NFC: detected"
                                                    : "NFC: unavailable",
                   "LED: confirm blink", "Audio: test from manager",
                   "Hold OK to return"});
      break;
    }
    case 7:
      reset_confirm = true;
      render_text({"Reset manager data?", "Deletes custom cards + access",
                   "Does NOT restore factory FW", "Hold OK 2s to confirm",
                   "UP/DOWN to cancel"});
      break;
    }
    return;
  }
  if (lifecycle.state == note4::State::Management)
    return;
  const char *keys[] = {"up", "down", "ok"};
  const char *suffix = gesture == note4::Gesture::Click         ? "click"
                       : gesture == note4::Gesture::DoubleClick ? "double"
                                                                : "long";
  action(str(field(settings(), "buttons"),
             (std::string(keys[key]) + "." + suffix).c_str()));
}
static void sleep_device(bool off) {
  if (transfers.load() || lifecycle.busy || uxQueueMessagesWaiting(requests))
    return;
  if (!visible_card)
    refresh_card(false);
  if (!close_management())
    return;
  if (board.nfc())
    board.nfc()->PowerOff();
  zectrix_epd_power_off(epd);
  bw_base = false;
  gpio_set_level(ZECTRIX_AUDIO_PA, 0);
  board.SetPowerLed(false);
  board.SetAudioPower(false);
  // Never enter level-triggered sleep with the wake button still held.
  while (!gpio_get_level(ZECTRIX_BUTTON_OK) ||
         !gpio_get_level(ZECTRIX_BUTTON_DOWN))
    vTaskDelay(pdMS_TO_TICKS(20));
  if (off) {
    lifecycle.state = note4::State::Off;
    board.CutBatteryPower();
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    esp_deep_sleep_start();
  }
  lifecycle.state = note4::State::Sleeping;
  rtc_gpio_init(ZECTRIX_VBAT_LATCH);
  rtc_gpio_set_direction(ZECTRIX_VBAT_LATCH, RTC_GPIO_MODE_OUTPUT_ONLY);
  rtc_gpio_set_level(ZECTRIX_VBAT_LATCH, 1);
  rtc_gpio_hold_en(ZECTRIX_VBAT_LATCH);
  for (auto pin : {ZECTRIX_BUTTON_OK, ZECTRIX_BUTTON_DOWN}) {
    rtc_gpio_init(pin);
    rtc_gpio_set_direction(pin, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pullup_en(pin);
    rtc_gpio_pulldown_dis(pin);
  }
  esp_sleep_enable_ext1_wakeup_io((1ULL << ZECTRIX_BUTTON_OK) |
                                      (1ULL << ZECTRIX_BUTTON_DOWN),
                                  ESP_EXT1_WAKEUP_ANY_LOW);
  int64_t now = epoch();
  if (next_wake > 0 && now > 0)
    esp_sleep_enable_timer_wakeup(
        uint64_t(std::max(int64_t(1), next_wake - now)) * 1000000ULL);
  gpio_deep_sleep_hold_en();
  ESP_LOGI(tag, "entering deep sleep; scheduled=%d", next_wake > 0);
  esp_deep_sleep_start();
}
void run() {
  setenv("TZ", "UTC0", 1);
  tzset();
  requests = xQueueCreate(4, sizeof(Request *));
  ESP_ERROR_CHECK(nvs_flash_init());
  ESP_ERROR_CHECK(nvs_open("note4_mgr", NVS_READWRITE, &auth_nvs));
  admin_token = nvs_string("token");
  if (admin_token.empty()) {
    admin_token = token_hex(32);
    nvs_save("token", admin_token);
  }
  ap_password = nvs_string("ap_password");
  if (ap_password.empty()) {
    ap_password = token_hex(6);
    nvs_save("ap_password", ap_password);
  }
  const auto saved_profiles = nvs_string("net_profiles");
  if (!saved_profiles.empty()) {
    Json parsed(cJSON_Parse(saved_profiles.c_str()));
    profiles_healthy = profiles_load(parsed.get(), profiles);
  } else {
    // Legacy credentials are retained in the Home slot; no automatic
    // connection.
    profiles.home = {nvs_string("ssid"), nvs_string("wifi_pwd")};
    nvs_save("net_profiles", dump(profiles_json(profiles, true).get()));
  }
  ESP_ERROR_CHECK(board.Init(false));
  store.init();
  canvas_buffer.reset(new (std::nothrow) ZectrixCanvas);
  clock_buffer.reset(new (std::nothrow) ZectrixCanvas);
  ESP_ERROR_CHECK(canvas_buffer && clock_buffer ? ESP_OK : ESP_ERR_NO_MEM);
  zectrix_epd_config_t config;
  zectrix_epd_get_default_config(&config);
  ESP_ERROR_CHECK(zectrix_epd_new(&config, &epd));
  if (!epoch() && board.rtc()) {
    tm value = {};
    if (board.rtc()->GetTime(value) && value.tm_year >= 124) {
      timeval tv = {};
      tv.tv_sec = mktime(&value);
      settimeofday(&tv, nullptr);
    }
  }
  if (board.nfc())
    board.nfc()->PowerOff();
  lifecycle.state = note4::State::Display;
  lifecycle.activity(millis());
  lifecycle.powered_management = boolean(settings(), "poweredManagement");
  if (!last_interval)
    last_interval = epoch();
  if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_TIMER)
    recalculate();
  if (!store.healthy) {
    lifecycle.state = note4::State::Menu;
    selected_menu = 7;
    draw_menu();
  } else
    refresh_card(false);
  constexpr std::array<gpio_num_t, 3> pins = {
      ZECTRIX_BUTTON_UP, ZECTRIX_BUTTON_DOWN, ZECTRIX_BUTTON_OK};
  std::array<note4::ButtonTracker, 3> trackers = {
      note4::ButtonTracker(!gpio_get_level(pins[0])),
      note4::ButtonTracker(!gpio_get_level(pins[1])),
      note4::ButtonTracker(!gpio_get_level(pins[2]))};
  std::array<int, 3> sampled = {gpio_get_level(pins[0]),
                                gpio_get_level(pins[1]),
                                gpio_get_level(pins[2])};
  auto stable = sampled;
  std::array<uint64_t, 3> changed = {0, 0, 0};
  uint32_t shown_pin = 0;
  auto initial_power = board.ReadPowerSnapshot().charge;
  bool previous_charge = initial_power.power_present;
  bool previous_charging = initial_power.charging;
  uint64_t power_checked = millis();
  while (true) {
    uint64_t now = millis();
    auto touched = transport_touch.load();
    if (touched > lifecycle.last_activity_ms)
      lifecycle.activity(touched);
    Request *req = nullptr;
    if (xQueueReceive(requests, &req, 0) == pdTRUE) {
      lifecycle.busy++;
      req->result = handle(req->body, req->ble);
      lifecycle.busy--;
      Json operation(cJSON_ParseWithLength(req->body.data(), req->body.size()));
      if (str(operation.get(), "op") != "status")
        lifecycle.activity(millis());
      xSemaphoreGive(req->done);
    }
    for (size_t i = 0; i < pins.size(); ++i) {
      int level = gpio_get_level(pins[i]);
      if (level != sampled[i]) {
        sampled[i] = level;
        changed[i] = now;
      }
      if (now - changed[i] >= 40)
        stable[i] = sampled[i];
      const bool immediate = lifecycle.state == note4::State::Menu ||
                             lifecycle.state == note4::State::Management;
      button(i, trackers[i].update(!stable[i], now, immediate));
    }
    ble_tick();
    network_tick();
    if (open && lifecycle.state == note4::State::Management && !visible_card &&
        claim_id.empty()) {
      auto current_network = network_status();
      if (dump(current_network.get()) != shown_network)
        draw_management();
    }
    if (close_pending)
      close_management();
    if (passkey.load() != shown_pin && open && claim_id.empty()) {
      shown_pin = passkey.load();
      draw_management();
    }
    if (!claim_id.empty() && now > claim_expiry) {
      claim_id.clear();
      claim_approved = false;
      draw_management();
    }
    if (now - power_checked >= 5000) {
      auto power = board.ReadPowerSnapshot().charge;
      if (power.power_present != previous_charge ||
          power.charging != previous_charging) {
        previous_charge = power.power_present;
        previous_charging = power.charging;
        trigger(note4::Charge);
      }
      power_checked = now;
    }
    auto wall = epoch();
    if (next_wake > 0 && wall >= next_wake) {
      if (!note4::quiet_at(current_policy(), wall))
        lifecycle.request(note4::Interval | note4::Daily | note4::Clock);
      auto p = current_policy();
      if (p.interval_s && wall - last_interval >= p.interval_s)
        last_interval = wall;
      recalculate();
    }
    if (lifecycle.pending && lifecycle.state != note4::State::Menu &&
        claim_id.empty()) {
      auto reasons = lifecycle.take_refresh();
      // Keep access details readable until an explicit client save/refresh.
      // Background charge/clock/schedule work must not hide the only access
      // code.
      const bool access_screen =
          lifecycle.state == note4::State::Management && !visible_card;
      if (reasons &&
          (!access_screen || (reasons & (note4::Saved | note4::Client)))) {
        refresh_card(force_full);
        force_full = false;
      }
    }
    if (lifecycle.state == note4::State::Menu &&
        now - lifecycle.last_activity_ms >= 30000) {
      reset_confirm = false;
      lifecycle.state = note4::State::Display;
      refresh_card(false);
    }
    if (!transfers.load() && !lifecycle.busy &&
        (sleep_pending || shutdown_pending ||
         lifecycle.can_sleep(now, previous_charge))) {
      sleep_device(shutdown_pending);
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}
} // namespace manager
extern "C" void app_main() {
  // Assert the power latch before NVS/filesystem/peripheral initialization.
  rtc_gpio_hold_dis(ZECTRIX_VBAT_LATCH);
  rtc_gpio_deinit(ZECTRIX_VBAT_LATCH);
  gpio_hold_dis(ZECTRIX_VBAT_LATCH);
  gpio_set_direction(ZECTRIX_VBAT_LATCH, GPIO_MODE_OUTPUT);
  gpio_set_level(ZECTRIX_VBAT_LATCH, 1);
  gpio_hold_en(ZECTRIX_VBAT_LATCH);
  manager::run();
}
