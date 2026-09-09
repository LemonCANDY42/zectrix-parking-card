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
#include "access_screen.h"
#include "ui_text.h"
#include "clock_screen.h"
#include "power_history.h"
#include "power_led.h"
#include "power_estimate.h"
#include "status_overlay.h"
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
static bool profiles_healthy = true;
enum class MenuPage { Root, Networks, Settings, Language, Power };
static MenuPage menu_page = MenuPage::Root, network_parent = MenuPage::Root;
static int selected_network = 0, selected_setting = 0, selected_language = 0;
static bool bluetooth_screen = false;
static bool enable_confirm = false;
static NetworkMode pending_mode = NetworkMode::Off;
static std::string shown_bluetooth;
static std::string shown_network;
static std::string claim_id;
static bool claim_approved = false, reset_confirm = false, force_full = false,
            shutdown_pending = false, sleep_pending = false;
static uint64_t claim_expiry = 0;
static int selected_menu = 0, displayed_revision = -1, partial_count = 0;
static std::vector<uint8_t> last_frame;
static bool bw_base = false;
static uint64_t status_until = 0;
static std::vector<uint8_t> status_background;
static bool status_background_card = false;
static void clear_status_overlay() {
  status_until=0;
  status_background.clear();
}

static const char *menu_entries[] = {
    "Bluetooth management",   "Wi-Fi + Web management",
    "Return to card",         "Sleep now",
    "Power off (keep image)", "Clear ghosting",
    "Hardware checks",        "Device settings"};
static constexpr int menu_count = 8;
static constexpr const char *tag = "note4";
RTC_DATA_ATTR static uint32_t visible_crc = 0;
RTC_DATA_ATTR static bool visible_card = false;
RTC_DATA_ATTR static int64_t next_wake = 0, last_interval = 0, last_updated = 0,
                             parked_at = 0;
RTC_DATA_ATTR static int64_t power_next_sample = 0;
static PowerHistory power_history;
static ZectrixPowerSnapshot power_snapshot;
static uint32_t power_boot = 0;
static uint64_t power_changed_ms = 0, power_written_ms = 0;
static int power_candidate = -1;
static bool power_first = true, power_write_ok = true, power_clock_changed = false;
static bool sampling_wake = false, powered_idle = false;
static uint64_t power_view_updated = 0;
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
static void poll_power() {
  power_snapshot = board.ReadPowerSnapshot();
  const auto &charge = power_snapshot.charge;
  power_led_base(charge.charging ? LedBase::Charging : LedBase::Off);
  const int context = (network_active() ? 1 : 0) | (ble_active() ? 2 : 0);
  const int candidate = int(charge.state) | (context << 4) | (power_snapshot.battery_valid ? 128 : 0);
  const auto now = millis();
  if (candidate != power_candidate) {
    power_candidate = candidate;
    power_changed_ms = now;
    if (charge.fault || charge.no_battery) power_led_signal(LedEvent::Error);
  }
  // A stable observation is required; charger startup/debounce is not a session.
  if (now - power_changed_ms < 1600 || now - power_written_ms < 1600) return;
  const auto wall = epoch();
  const auto &rows = power_history.readings();
  const auto last = rows.empty() ? nullptr : &rows.back();
  const bool cold = power_first && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_UNDEFINED;
  const bool changed = last && (last->charge != int(charge.state) || last->context != context ||
    (last->percent >= 0) != power_snapshot.battery_valid);
  const uint32_t interval = charge.full ? 21600 : charge.power_present ? 900 : 3600;
  const bool due = wall ? !power_next_sample || wall >= power_next_sample : now-power_written_ms >= interval*1000ULL;
  if (!last || cold || changed || power_clock_changed || due) {
    PowerReading row;
    row.epoch=wall;row.session=power_boot;row.uptime=now/1000;
    row.millivolts=std::min(6000,int(power_snapshot.battery_mv));
    row.percent=power_snapshot.battery_valid ? power_snapshot.battery_percent : -1;
    row.charge=int(charge.state);row.context=context;
    row.reason=power_clock_changed ? PowerReason::ClockChange : cold ? PowerReason::ColdStart : changed ? PowerReason::Transition : PowerReason::Sample;
    power_write_ok=power_history.append(row);
    ESP_LOGI(tag,"power state=%d valid=%d mv=%u pct=%u history=%lu saved=%d",int(charge.state),power_snapshot.battery_valid,unsigned(power_snapshot.battery_mv),unsigned(power_snapshot.battery_percent),static_cast<unsigned long>(power_history.revision()),power_write_ok);
    power_written_ms=now;
    if (power_write_ok) {
      power_next_sample=wall ? wall+interval : 0;
      power_clock_changed=false;power_first=false;
    }
  } else power_first=false;
}
static const char *charge_label() {
  switch (power_snapshot.charge.state) {
    case ChargeStatus::State::kPrecharge: return "Charging / low voltage";
    case ChargeStatus::State::kConstantCurrent: return "Charging";
    case ChargeStatus::State::kConstantVoltage: return "Charging / topping off";
    case ChargeStatus::State::kFull: return "Fully charged";
    case ChargeStatus::State::kNoBattery: return "No battery detected";
    case ChargeStatus::State::kFault: return "Charging fault";
    default: return "On battery";
  }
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
                                      kind == "datetime" || kind == "weekday" || kind == "elapsed"), current_card());
}
static void recalculate() {
  next_wake = note4::next_due(current_policy(), epoch(), last_interval);
}
// One owner for every rendered surface: cards, menu, pairing and diagnostics.
// Driver shadow is valid only while powered following successful B/W full
// refresh.
static bool present_frame(std::vector<uint8_t> frame, bool gray, bool force,
                          bool card_surface, bool status_surface = false) {
  if (!status_surface) clear_status_overlay();
  const uint32_t crc = note4::crc32(frame.data(), frame.size());
  const bool unchanged = last_frame == frame && !last_frame.empty();
  if (!force && unchanged) {
    visible_card = card_surface;
    if (card_surface)
      displayed_revision = number(store.state(), "revision");
    return true;
  }
  ESP_LOGI(tag, "display begin surface=%s gray=%d bytes=%u force=%d",
           status_surface ? "status" : card_surface ? "card" : "ui", gray,
           unsigned(frame.size()), force);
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
static void render_text(const std::vector<std::string> &lines, bool main_menu = false) {
  auto &canvas = *canvas_buffer;
  canvas.Clear();
  ui_text(canvas, 16, 14, "NOTE4 / MANAGER", 2, main_menu ? UiFont::Menu : UiFont::Body);
  const auto battery_text = power_snapshot.battery_valid ? std::to_string(power_snapshot.battery_percent) + "%" : "--%";
  ui_text_raw(canvas, 336 - int(battery_text.size()) * 8, 23, battery_text.c_str());
  canvas.Rect(344, 24, 24, 13);canvas.FillRect(368,28,3,5,true);
  if(power_snapshot.battery_valid) canvas.FillRect(347,27,18*power_snapshot.battery_percent/100,7,true);
  canvas.Line(16, 51, 384, 51);
  int y = main_menu ? 60 : 66;
  for (const auto &line : lines) {
    ui_text(canvas, 16, y, line.c_str());
    y += main_menu ? 29 : 24;
    if (y > 280)
      break;
  }
  present_frame(
      std::vector<uint8_t>(canvas.data(), canvas.data() + canvas.size()), false,
      false, false);
}
static void draw_menu() {
  std::vector<std::string> lines;
  if (menu_page == MenuPage::Power) {
    char voltage[40];snprintf(voltage,sizeof(voltage),"Voltage: %.3f V",power_snapshot.battery_mv/1000.0);
    lines = {"Battery status", "Estimated level: " + (power_snapshot.battery_valid ? std::to_string(power_snapshot.battery_percent)+"%" : "--"),
      voltage,charge_label(),"Bluetooth: " + ble_status(),
      std::string("Wi-Fi: ") + (network_active() ? "On" : "Off"),
      power_history.healthy() && power_write_ok ? "History saved on device" : "History storage unavailable",
      "Forecast: open app or web", "Hold OK for settings"};
    power_view_updated=millis();
  } else if (menu_page == MenuPage::Language) {
    const char *entries[] = {"简体中文", "English", "Back"};
    lines.push_back("Language / 语言");
    for (int i = 0; i < 3; ++i)
      lines.push_back(std::string(i == selected_language ? "> " : "  ") + entries[i]);
  } else if (menu_page == MenuPage::Settings) {
    lines.push_back("Device settings");
    const std::string entries[] = {
      std::string("Bluetooth: ") + (ble_active() ? "On / turn off" : "Off / turn on"),
      std::string("Wi-Fi: ") + (network_active() ? "On / turn off" : "Off / choose network"),
      "Language / 语言", "Battery status", "Reset manager data", "Back"};
    for (int i = 0; i < 6; ++i)
      lines.push_back(std::string(i == selected_setting ? "> " : "  ") + entries[i]);
    lines.push_back("Radios turn off during sleep");
  } else if (menu_page == MenuPage::Networks) {
    const char *entries[] = {"Device hotspot", "Mobile Wi-Fi (U60 Pro)",
                             "Home Wi-Fi (Xiaomi)", "Wi-Fi off", "Configure networks", "Back"};
    for (int i = 0; i < 6; ++i)
      lines.push_back(std::string(i == selected_network ? "> " : "  ") + entries[i]);
    lines.push_back("Router Wi-Fi must use 2.4 GHz");
  } else {
    for (int i = 0; i < menu_count; ++i)
      lines.push_back(std::string(i == selected_menu ? "> " : "  ") +
                      menu_entries[i]);
    if (!store.healthy)
      lines.push_back("Storage needs initialization");
  }
  render_text(lines, menu_page == MenuPage::Root && store.healthy);
}
static void draw_management() {
  auto net = network_status();
  shown_network = dump(net.get());
  shown_bluetooth = ble_status();
  auto &canvas = *canvas_buffer;
  canvas.Clear();
  ui_text(canvas, 16, 14, "NOTE4 / MANAGER", 2);
  canvas.Line(16, 51, 384, 51);
  if (bluetooth_screen) {
    render_text({"Bluetooth management", "Bluetooth: " + ble_status(),
      "Open the NOTE4 iPhone app", "Tap Connect, then choose NOTE4",
      "Safari cannot connect over BLE",
      passkey.load() ? "BLE PIN: " + std::to_string(passkey.load()) : "Enter PIN when phone asks",
      "Access code: " + access_code, "Hold OK for menu"});
    return;
  }
  const auto mode = str(net.get(), "mode"), state = str(net.get(), "state");
  const std::string title = mode == "hotspot"  ? "Device hotspot"
                            : mode == "mobile" ? "Mobile Wi-Fi / U60 Pro"
                            : mode == "home"   ? "Home Wi-Fi / Xiaomi"
                                               : "Bluetooth management";
  const auto address = str(net.get(), "address");
  if (mode == "hotspot" && !address.empty()) {
    draw_hotspot_access(canvas, str(net.get(), "ssid"), ap_password,
                        str(net.get(), "managementUrl"), access_code,
                        passkey.load() ? std::to_string(passkey.load()) : "",
                        lifecycle.powered_management);
    present_frame(std::vector<uint8_t>(canvas.data(), canvas.data() + canvas.size()),
                  false, false, false);
    return;
  }
  ui_text(canvas, 16, 62, title.c_str());
  ui_text(canvas, 16, 86,
              (mode == "off" ? "Wi-Fi available from menu" : "Status: " + ui_translate(state))
                  .c_str());
  std::string name = str(net.get(), "ssid");
  if (name.size() > 38)
    name = name.substr(0, 35) + "...";
  ui_text(canvas, 16, 110, name.c_str());
  if (!address.empty()) {
    const auto url = str(net.get(), "managementUrl");
    ui_text(canvas, 16, 134, url.c_str());
    draw_access_qr(canvas, url, 268, 158, 116);
  } else if (state == "failed")
    ui_text(canvas, 16, 134, "Hold OK: choose hotspot");
  ui_text(canvas, 16, 160, ("Access code: " + access_code).c_str());
  if (mode == "hotspot") {
    ui_text(canvas, 16, 184, "Wi-Fi key:");
    ui_text(canvas, 16, 208, ap_password.c_str());
  } else if (!str(net.get(), "error").empty()) {
    ui_text(canvas, 16, 184, str(net.get(), "error").c_str());
  } else if (!last_error.empty()) {
    ui_text(canvas, 16, 184, last_error.c_str());
  } else if (boolean(net.get(), "mdns"))
    ui_text(canvas, 16, 184, boolean(net.get(), "https") ? "https://note4.local" : "http://note4.local");
  if (passkey.load())
    ui_text(canvas, 16, 234,
                ("BLE PIN: " + std::to_string(passkey.load())).c_str());
  else
    ui_text(canvas, 16, 234, "OK hold: menu");
  ui_text(canvas, 16, 280,
              lifecycle.powered_management ? "Idle 5 min / powered: stay open"
                                           : "Closes after 5 min idle");
  present_frame(
      std::vector<uint8_t>(canvas.data(), canvas.data() + canvas.size()), false,
      false, false);
}
static void restore_management_surface() {
  if (lifecycle.state == note4::State::Menu) draw_menu();
  else draw_management();
}
// Temporarily close admission before changing radios. No in-flight RPC or
// staged BLE upload may lose its transport during a device-side switch.
static bool pause_admission() {
  {
    std::lock_guard<std::mutex> lock(admission);
    if (!transfers.load() && claim_id.empty()) { open = false; return true; }
  }
  render_text({"Transfer in progress", "Try again after it completes", "Hold OK for menu"});
  return false;
}
static void stop_radio(bool wifi) {
  if (!pause_admission()) return;
  if (wifi) network_stop(); else ble_stop();
  open = ble_active() || network_active();
  if (!open) { access_code.clear(); passkey = 0; }
  draw_menu();
}
static void begin_management(NetworkMode requested) {
  if (!pause_admission()) return;
  close_pending = false;
  menu_page = MenuPage::Root;
  lifecycle.state = note4::State::Management;
  lifecycle.activity(millis());
  if (access_code.empty()) access_code = std::to_string(100000 + esp_random() % 900000);
  bluetooth_screen = requested == NetworkMode::Off;
  if (bluetooth_screen) {
    ble_start();
    last_error.clear();
  } else {
    const char *target = requested == NetworkMode::Hotspot ? "hotspot" : requested == NetworkMode::Mobile ? "mobile" : "home";
    auto net = network_status();
    if (str(net.get(), "mode") != target || str(net.get(), "state") == "failed" || !network_active()) {
      network_stop();
      const auto &profile = requested == NetworkMode::Mobile ? profiles.mobile : profiles.home;
      last_error = network_start(requested, profile.ssid, profile.password, ap_password);
    }
  }
  open = true;
  draw_management();
}
static void request_management(NetworkMode requested) {
  if ((requested == NetworkMode::Off && !ble_active()) ||
      (requested != NetworkMode::Off && !network_active())) {
    lifecycle.state = note4::State::Menu;
    pending_mode = requested;
    enable_confirm = true;
    render_text({requested == NetworkMode::Off ? "Bluetooth is off" : "Wi-Fi is off",
      "Press OK to enable and manage", "UP/DOWN to cancel"});
  } else begin_management(requested);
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
static bool compose_card(std::vector<uint8_t> &frame, bool &gray) {
  auto card = current_card();
  if (!card) return false;
  frame = unb64(str(card, "frame"));
  gray = str(card, "mode") == "gray";
  if (auto clock = current_clock(); clock && !gray) {
    auto &canvas = *canvas_buffer;
    memcpy(canvas.data(), frame.data(), frame.size());
    int x = number(clock, "x"), y = number(clock, "y"), w = number(clock, "w"),
        h = number(clock, "h");
    canvas.FillRect(x, y, w, h, false);
    // Clock uses a bounded raster overlay, clipped to its reserved rectangle.
    auto &overlay = *clock_buffer;
    overlay.Clear();
    ClockStyle style;
    style.format=str(clock,"format","time");style.style=str(clock,"clockStyle","digital");style.font=str(clock,"font","unifont");
    style.font_size=number(clock,"fontSize",16);style.hour12=boolean(clock,"hour12");style.show_date=boolean(clock,"showDate");style.show_weekday=boolean(clock,"showWeekday");
    draw_clock(overlay,w,h,style,{epoch(),parked_at,last_updated,number(settings(),"timezoneMinutes",480)});
    for (int dy = 0; dy < h; ++dy)
      for (int dx = 0; dx < w; ++dx) {
        bool black = !(overlay.data()[dy * 50 + dx / 8] & (0x80 >> (dx % 8)));
        canvas.Pixel(x + dx, y + dy, black);
      }
    memcpy(frame.data(), canvas.data(), frame.size());
  }
  return true;
}
static void refresh_card(bool force) {
  std::vector<uint8_t> frame;
  bool gray=false;
  if (!compose_card(frame,gray)) {
    render_text({"No cards yet", "Hold OK for menu", "Open management to add a card"});
    return;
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
static std::string estimate_label(const PowerEstimate &estimate, bool charging) {
  const auto prefix=ui_translate(charging?"Full: ":"Left: ");
  if (!estimate.available) {
    if (estimate.reason==PowerEstimate::Reason::Finishing) return ui_translate("Finishing");
    return prefix+ui_translate(estimate.reason==PowerEstimate::Reason::Low?"Charge now":
      estimate.reason==PowerEstimate::Reason::Invalid?"Unavailable":"No data");
  }
  double low=estimate.low_hours, high=estimate.high_hours;
  const char *unit="h";
  if(high<2) {low*=60;high*=60;unit="m";}
  else if(high>=48) {low/=24;high/=24;unit="d";}
  if(high>999) return prefix+ui_translate("Uncertain");
  char range[32];
  if(low<1) snprintf(range,sizeof(range),"<1-%d%s",std::max(1,int(std::ceil(high))),unit);
  else snprintf(range,sizeof(range),"%d-%d%s",int(std::floor(low)),std::max(1,int(std::ceil(high))),unit);
  return prefix+range;
}
static void hide_status_overlay() {
  if(!status_until) return;
  ESP_LOGI(tag, "status hide background=%u", unsigned(status_background.size()));
  auto frame=std::move(status_background);
  const bool card=status_background_card;
  status_until=0;
  if(!frame.empty()) {
    const bool gray=frame.size()==60000;
    present_frame(std::move(frame),gray,false,card,true);
  }
}
static void show_status_overlay(bool woke=false, bool idle=false) {
  if(lifecycle.state!=note4::State::Display) return;
  if(status_until) {hide_status_overlay();return;}
  ESP_LOGI(tag, "status show woke=%d idle=%d background=%u", woke, idle, unsigned(last_frame.size()));
  poll_power();
  auto frame=last_frame;
  if(frame.empty()) {
    bool gray=false;
    if(!compose_card(frame,gray))return;
  }
  StatusOverlay view;
  view.percent=power_snapshot.battery_valid?power_snapshot.battery_percent:-1;
  view.charge=int(power_snapshot.charge.state);
  view.woke=woke;view.powered_idle=idle;
  view.wifi=network_active();view.bluetooth=ble_active();
  view.scheduled=next_wake>0;view.muted=boolean(settings(),"muted");
  const bool charging=power_snapshot.charge.charging;
  const int context=(view.wifi?1:0)|(view.bluetooth?2:0);
  PowerEstimate estimate;
  if(power_history.healthy() && power_write_ok) estimate=charging?
    full_estimate(power_history.readings(),view.percent,epoch()):
    runtime_estimate(power_history.readings(),view.percent,epoch(),context);
  view.estimate=estimate_label(estimate,charging);
  status_background=frame;status_background_card=visible_card;
  if(!composite_status_overlay(frame,view)) {clear_status_overlay();return;}
  const bool gray=frame.size()==60000;
  if(present_frame(std::move(frame),gray,false,false,true)) {
    status_until=millis()+10000;
    lifecycle.activity(millis());sampling_wake=false;powered_idle=false;
  } else clear_status_overlay();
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
    last_interval = epoch();
    trigger(note4::Button, true);
    recalculate();
  } else
    last_error = error;
}
static Json status_json() {
  Json result(cJSON_CreateObject());
  const auto &power = power_snapshot;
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
  cJSON_AddNumberToObject(result.get(), "chargeState", int(power.charge.state));
  cJSON_AddBoolToObject(result.get(), "chargeFull", power.charge.full);
  cJSON_AddBoolToObject(result.get(), "batteryAbsent", power.charge.no_battery);
  cJSON_AddBoolToObject(result.get(), "chargeFault", power.charge.fault);
  cJSON_AddBoolToObject(result.get(), "powerHistoryHealthy", power_history.healthy() && power_write_ok);
  cJSON_AddNumberToObject(result.get(), "powerHistoryRevision", power_history.revision());
  cJSON_AddNumberToObject(result.get(), "powerNextSample", power_next_sample);
  cJSON_AddBoolToObject(result.get(), "storageHealthy", store.healthy);
  cJSON_AddNumberToObject(result.get(), "epoch", epoch());
  cJSON_AddNumberToObject(result.get(), "parkedAt", parked_at);
  cJSON_AddNumberToObject(result.get(), "updatedAt", last_updated);
  cJSON_AddNumberToObject(result.get(), "nextWake", next_wake);
  cJSON_AddStringToObject(result.get(), "error", last_error.c_str());
  cJSON_AddStringToObject(
      result.get(), "address",
      (network_active() ? network_address() : std::string()).c_str());
  cJSON_AddItemToObject(result.get(), "network", network_status().release());
  cJSON_AddStringToObject(result.get(), "bluetooth", ble_status().c_str());
  cJSON_AddStringToObject(result.get(), "language", ui_chinese() ? "zh" : "en");
  cJSON_AddBoolToObject(result.get(), "rtcDetected", board.rtc() != nullptr);
  cJSON_AddBoolToObject(result.get(), "nfcDetected", board.nfc() != nullptr);
  cJSON_AddStringToObject(result.get(), "hardwareAcceptance", "pending");
  return result;
}
static Json diagnostics() {
  Json result(cJSON_CreateObject());
  power_led_signal(LedEvent::Identify);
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
    if (enable_confirm || reset_confirm) return fail("busy");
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
      power_led_signal(LedEvent::Authorized);
      restore_management_surface();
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
  if (op == "power.history") return reply(r, power_history.json());
  if (op == "identify") { power_led_signal(LedEvent::Identify); return reply(r, status_json()); }
  if (op == "state.get")
    return reply(r, Json(cJSON_Duplicate(store.state(), true)));
  if (op == "status" || op == "activity")
    return reply(r, status_json());
  if (op == "state.put") {
    const auto old_active = str(store.state(), "activeId");
    const auto old_interval = current_policy().interval_s;
    std::string error;
    if (!store.commit(field(payload, "state"),
                      number(payload, "expectedRevision", -1), error))
      return fail(error);
    lifecycle.powered_management = boolean(settings(), "poweredManagement");
    if (old_active != str(store.state(), "activeId") || old_interval != current_policy().interval_s) last_interval = epoch();
    last_updated = epoch();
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
    power_clock_changed=true;power_next_sample=0;
    tm utc = {};
    gmtime_r(&tv.tv_sec, &utc);
    if (board.rtc())
      board.rtc()->SetTime(utc);
    last_interval = epoch();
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
    request_management(NetworkMode::Off);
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
      restore_management_surface();
    }
    return;
  }
  if (enable_confirm) {
    if (key == 2 && gesture == note4::Gesture::Click) {
      enable_confirm = false;
      begin_management(pending_mode);
    } else if (key != 2 || gesture == note4::Gesture::LongPress) {
      enable_confirm = false;
      draw_menu();
    }
    return;
  }
  if (reset_confirm) {
    if (key == 2 && gesture == note4::Gesture::LongPress) {
      if (!close_management()) { reset_confirm = false; render_text({"Transfer in progress", "Hold OK for menu"}); return; }
      std::string error;
      if (store.reset(error)) {
        power_write_ok=power_history.clear(store.healthy);power_next_sample=0;power_first=true;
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
    if (lifecycle.state == note4::State::Menu && (menu_page == MenuPage::Language || menu_page == MenuPage::Power)) {
      menu_page = MenuPage::Settings;
      draw_menu();
    } else if (lifecycle.state == note4::State::Menu && menu_page == MenuPage::Settings) {
      menu_page = MenuPage::Root;
      draw_menu();
    } else if (lifecycle.state == note4::State::Menu && menu_page == MenuPage::Networks) {
      menu_page = network_parent;
      draw_menu();
    } else if (lifecycle.state == note4::State::Menu) {
      close_pending = true;
      lifecycle.state = note4::State::Display;
      refresh_card(false);
    } else {
      lifecycle.state = note4::State::Menu;
      selected_menu = 0;
      menu_page = MenuPage::Root;
      draw_menu();
    }
    return;
  }
  if (lifecycle.state == note4::State::Menu) {
    if (gesture != note4::Gesture::Click)
      return;
    if (menu_page == MenuPage::Power) { if(key==2) {menu_page=MenuPage::Settings;draw_menu();} return; }
    if (menu_page == MenuPage::Language) {
      if (key < 2) selected_language = (selected_language + (key == 0 ? -1 : 1) + 3) % 3;
      else if (selected_language == 2) menu_page = MenuPage::Settings;
      else {
        const char *code = selected_language == 0 ? "zh" : "en";
        if (nvs_set_str(auth_nvs, "language", code) == ESP_OK && nvs_commit(auth_nvs) == ESP_OK)
          ui_set_chinese(selected_language == 0);
        else { render_text({"Language save failed", "Hold OK for menu"}); return; }
      }
      draw_menu();
      return;
    }
    if (menu_page == MenuPage::Settings) {
      if (key < 2) { selected_setting = (selected_setting + (key == 0 ? -1 : 1) + 6) % 6; draw_menu(); }
      else if (selected_setting == 0) {
        if (ble_active()) { stop_radio(false); }
        else request_management(NetworkMode::Off);
      } else if (selected_setting == 1) {
        if (network_active()) { stop_radio(true); }
        else { network_parent = MenuPage::Settings; menu_page = MenuPage::Networks; selected_network = 0; draw_menu(); }
      } else if (selected_setting == 2) {
        menu_page = MenuPage::Language; selected_language = ui_chinese() ? 0 : 1; draw_menu();
      } else if (selected_setting == 3) {
        menu_page=MenuPage::Power;draw_menu();
      } else if (selected_setting == 4) {
        reset_confirm = true;
        render_text({"Reset manager data?", "Deletes custom cards + access",
          "Does NOT restore factory FW", "Hold OK 2s to confirm", "UP/DOWN to cancel"});
      } else { menu_page = MenuPage::Root; draw_menu(); }
      return;
    }
    if (menu_page == MenuPage::Networks) {
      if (key < 2) {
        selected_network = (selected_network + (key == 0 ? -1 : 1) + 6) % 6;
        draw_menu();
      } else if (selected_network == 3) {
        stop_radio(true);
      } else if (selected_network == 4) {
        render_text({"Configure networks", "Open hotspot or saved Wi-Fi",
          "Scan the manager QR code", "Device > Configure Wi-Fi",
          "Save mobile and home profiles", "Hold OK to return"});
      } else if (selected_network == 5) {
        menu_page = network_parent;
        draw_menu();
      } else
        request_management(selected_network == 0   ? NetworkMode::Hotspot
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
      request_management(NetworkMode::Off);
      break;
    case 1:
      network_parent = MenuPage::Root;
      menu_page = MenuPage::Networks;
      selected_network = 0;
      draw_menu();
      break;
    case 2:
      close_pending = true;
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
      menu_page = MenuPage::Settings;
      selected_setting = 0;
      draw_menu();
      break;
    }
    return;
  }
  if (lifecycle.state == note4::State::Management)
    return;
  if (key==1 && gesture==note4::Gesture::LongPress) {
    show_status_overlay(false,powered_idle);
    return;
  }
  if(status_until) hide_status_overlay();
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
  poll_power();
  if (!off && millis()-power_changed_ms < 1600) return;
  if (!off && power_snapshot.charge.power_present) {
    sleep_pending=false;powered_idle=true;lifecycle.state=note4::State::Display;
    return;
  }
  if (!power_led_sleep()) {last_error="indicator_shutdown_failed";return;}
  if (board.nfc())
    board.nfc()->PowerOff();
  zectrix_epd_power_off(epd);
  bw_base = false;
  gpio_set_level(ZECTRIX_AUDIO_PA, 0);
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
  for (auto pin : {CHARGE_DETECT_GPIO,CHARGE_FULL_GPIO}) {
    rtc_gpio_init(pin);rtc_gpio_set_direction(pin,RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pullup_dis(pin);rtc_gpio_pulldown_dis(pin);
  }
  ESP_ERROR_CHECK(esp_sleep_enable_ext1_wakeup_io((1ULL << ZECTRIX_BUTTON_OK) |
      (1ULL << ZECTRIX_BUTTON_DOWN) | (1ULL << CHARGE_DETECT_GPIO), ESP_EXT1_WAKEUP_ANY_LOW));
  ESP_ERROR_CHECK(esp_sleep_enable_ext0_wakeup(CHARGE_FULL_GPIO,1));
  const int64_t now = epoch();
  int64_t due=next_wake;
  if (power_next_sample>0 && (!due || power_next_sample<due)) due=power_next_sample;
  if (due>0 && now>0) ESP_ERROR_CHECK(esp_sleep_enable_timer_wakeup(
      uint64_t(std::max(int64_t(1),due-now))*1000000ULL));
  gpio_deep_sleep_hold_en();
  ESP_LOGI(tag, "entering deep sleep; scheduled=%d", next_wake > 0);
  esp_deep_sleep_start();
}
void run() {
  const bool down_wake=esp_sleep_get_wakeup_cause()==ESP_SLEEP_WAKEUP_EXT1 &&
    (esp_sleep_get_ext1_wakeup_status() & (1ULL<<ZECTRIX_BUTTON_DOWN));
  note4::WakeStatusHold wake_hold(down_wake,millis());
  bool wake_status_pending=false;
  setenv("TZ", "UTC0", 1);
  tzset();
  requests = xQueueCreate(4, sizeof(Request *));
  ESP_ERROR_CHECK(nvs_flash_init());
  ESP_ERROR_CHECK(nvs_open("note4_mgr", NVS_READWRITE, &auth_nvs));
  ui_set_chinese(nvs_string("language") != "en");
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
  power_history.init(store.healthy);power_boot=esp_random();
  power_led_init();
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
  // Prime the official charger decoder before recording or deciding to sleep.
  for (int n=0;n<20;++n) {
    poll_power();
    wake_status_pending |= wake_hold.update(!gpio_get_level(ZECTRIX_BUTTON_DOWN),millis());
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  if (board.nfc())
    board.nfc()->PowerOff();
  sampling_wake=esp_sleep_get_wakeup_cause()==ESP_SLEEP_WAKEUP_TIMER &&
    visible_card && (!next_wake || epoch()<next_wake);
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
    menu_page = MenuPage::Settings;
    selected_setting = 4;
    draw_menu();
  } else if (!sampling_wake)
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
  auto initial_power = power_snapshot.charge;
  bool previous_charge = initial_power.power_present;
  bool previous_charging = initial_power.charging;
  uint64_t power_checked = millis();
  bool previous_ble_connected=false, previous_network_ready=false;
  while (true) {
    uint64_t now = millis();
    auto touched = transport_touch.load();
    if (touched > lifecycle.last_activity_ms)
      lifecycle.activity(touched);
    wake_status_pending |= wake_hold.update(!gpio_get_level(ZECTRIX_BUTTON_DOWN),now);
    if(wake_status_pending) {wake_status_pending=false;show_status_overlay(true);}
    if(status_until && now>=status_until) hide_status_overlay();
    Request *req = nullptr;
    if (xQueueReceive(requests, &req, 0) == pdTRUE) {
      lifecycle.busy++;
      req->result = handle(req->body, req->ble);
      lifecycle.busy--;
      Json operation(cJSON_ParseWithLength(req->body.data(), req->body.size()));
      const auto op=str(operation.get(),"op");
      if (op != "status" && op != "power.history") lifecycle.activity(millis());
      sampling_wake=false;powered_idle=false;
      xSemaphoreGive(req->done);
    }
    for (size_t i = 0; i < pins.size(); ++i) {
      int level = gpio_get_level(pins[i]);
      if (level != sampled[i]) {
        sampled[i] = level;
        changed[i] = now;
      }
      if (now - changed[i] >= 40) {
        stable[i] = sampled[i];
      }
      const bool immediate = lifecycle.state == note4::State::Menu ||
                             lifecycle.state == note4::State::Management;
      const auto gesture=trackers[i].update(!stable[i],now,immediate);
      if(gesture!=note4::Gesture::None) sampling_wake=false;
      if(gesture!=note4::Gesture::None) ESP_LOGI(tag, "button key=%u gesture=%d", unsigned(i), int(gesture));
      button(i,gesture);
      if(gesture!=note4::Gesture::None) powered_idle=false;
    }
    ble_tick();
    network_tick();
    const bool ble_connected=ble_status()=="Connected";
    const auto connection=network_status();
    const bool network_ready=str(connection.get(),"mode")!="hotspot" && str(connection.get(),"state")=="connected";
    if((ble_connected && !previous_ble_connected) || (network_ready && !previous_network_ready)) power_led_signal(LedEvent::Connected);
    previous_ble_connected=ble_connected;previous_network_ready=network_ready;
    if (open && lifecycle.state == note4::State::Management && !visible_card &&
        claim_id.empty()) {
      auto current_network = network_status();
      if (dump(current_network.get()) != shown_network || ble_status() != shown_bluetooth)
        draw_management();
    }
    if (close_pending)
      close_management();
    if (passkey.load() != shown_pin && open && claim_id.empty() &&
        lifecycle.state == note4::State::Management) {
      shown_pin = passkey.load();
      draw_management();
    }
    if (!claim_id.empty() && now > claim_expiry) {
      claim_id.clear();
      claim_approved = false;
      restore_management_surface();
    }
    if (now - power_checked >= 100) {
      poll_power();
      auto power = power_snapshot.charge;
      if (power.power_present != previous_charge ||
          power.charging != previous_charging) {
        previous_charge = power.power_present;
        previous_charging = power.charging;
        trigger(note4::Charge);
      }
      power_checked = now;
    }
    if(menu_page==MenuPage::Power && lifecycle.state==note4::State::Menu && claim_id.empty() && now>=power_view_updated && now-power_view_updated>=15000) draw_menu();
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
    if (lifecycle.state == note4::State::Menu && claim_id.empty() &&
        now - lifecycle.last_activity_ms >= 30000) {
      reset_confirm = enable_confirm = false;
      close_pending = true;
      lifecycle.state = note4::State::Display;
      refresh_card(false);
    }
    if (!status_until && !transfers.load() && !lifecycle.busy &&
        (sleep_pending || shutdown_pending ||
         (sampling_wake && now>=3000) ||
         (!powered_idle && lifecycle.can_sleep(now, previous_charge)) ||
         (powered_idle && !previous_charge))) {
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
