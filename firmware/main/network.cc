#include "esp_event.h"
#include "web-font-assets.h"
#include "esp_http_server.h"
#include "esp_https_server.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "manager.h"
#include "mdns.h"
#include <cstring>
#include <mutex>

namespace manager {
static httpd_handle_t server = nullptr;
static httpd_handle_t tls_server = nullptr;
static std::atomic<bool> tls_ready{false};
#ifdef NOTE4_LOCAL_HTTPS
extern const uint8_t cert_start[] asm("_binary_note4_server_cert_start");
extern const uint8_t cert_end[] asm("_binary_note4_server_cert_end");
extern const uint8_t key_start[] asm("_binary_note4_server_key_start");
extern const uint8_t key_end[] asm("_binary_note4_server_key_end");
extern const uint8_t profile_start[] asm("_binary_note4_profile_start");
extern const uint8_t profile_end[] asm("_binary_note4_profile_end");
#endif
static bool secure_request(httpd_req_t *req) { return httpd_get_global_user_ctx(req->handle) != nullptr; }

static bool initialized = false;
static std::atomic<bool> started{false};
static esp_netif_t *station = nullptr, *ap = nullptr;
static std::mutex network_mutex;
static NetworkMode mode = NetworkMode::Off;
static std::string address, active_ssid, failure;
static note4::NetworkJoin join;
static bool accepting = false, mdns_ready = false;
static esp_event_handler_instance_t wifi_handler, ip_handler;
static std::atomic<bool> dns_running{false};
extern const uint8_t web_start[] asm("_binary_web_html_gz_start");
extern const uint8_t web_end[] asm("_binary_web_html_gz_end");
extern const uint8_t body_font_start[] asm("_binary_font_body_woff2_start");
extern const uint8_t body_font_end[] asm("_binary_font_body_woff2_end");
extern const uint8_t heading_font_start[] asm("_binary_font_heading_woff2_start");
extern const uint8_t heading_font_end[] asm("_binary_font_heading_woff2_end");
static uint64_t now_ms() { return esp_timer_get_time() / 1000; }
static const char *mode_name(NetworkMode value) {
  switch (value) {
  case NetworkMode::Hotspot:
    return "hotspot";
  case NetworkMode::Mobile:
    return "mobile";
  case NetworkMode::Home:
    return "home";
  default:
    return "off";
  }
}
static void wifi_event(void *, esp_event_base_t, int32_t id, void *data) {
  std::lock_guard<std::mutex> lock(network_mutex);
  if (!started || mode == NetworkMode::Hotspot)
    return;
  if (id == WIFI_EVENT_STA_START) {
    accepting = true;
    join.start(now_ms());
  } else if (id == WIFI_EVENT_STA_DISCONNECTED && accepting) {
    const int reason =
        static_cast<wifi_event_sta_disconnected_t *>(data)->reason;
    failure = reason == WIFI_REASON_NO_AP_FOUND ? "network_not_found"
              : (reason == WIFI_REASON_AUTH_FAIL ||
                 reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
                 reason == WIFI_REASON_HANDSHAKE_TIMEOUT)
                  ? "authentication_failed"
                  : "connection_lost";
    address.clear();
    join.disconnected(now_ms());
  }
}
static void ip_event(void *, esp_event_base_t, int32_t id, void *data) {
  std::lock_guard<std::mutex> lock(network_mutex);
  if (!started || !accepting || mode == NetworkMode::Hotspot || join.failed)
    return;
  if (id == IP_EVENT_STA_GOT_IP) {
    auto event = static_cast<ip_event_got_ip_t *>(data);
    if (event->esp_netif != station)
      return;
    char buffer[32];
    snprintf(buffer, sizeof(buffer), IPSTR, IP2STR(&event->ip_info.ip));
    address = buffer;
    failure.clear();
    join.connected();
  } else if (id == IP_EVENT_STA_LOST_IP) {
    address.clear();
    failure = "ip_address_lost";
    join.disconnected(now_ms());
  }
}
bool network_active() { return started.load(); }
std::string network_address() {
  std::lock_guard<std::mutex> lock(network_mutex);
  return address;
}
Json network_status() {
  std::lock_guard<std::mutex> lock(network_mutex);
  Json j(cJSON_CreateObject());
  cJSON_AddStringToObject(j.get(), "mode", mode_name(mode));
  cJSON_AddStringToObject(
      j.get(), "state",
      !started ? (mode == NetworkMode::Off ? "off" : "failed")
      : mode == NetworkMode::Hotspot || join.ready ? "connected"
      : join.failed                                ? "failed"
                                                   : "connecting");
  cJSON_AddStringToObject(j.get(), "ssid", active_ssid.c_str());
  cJSON_AddStringToObject(j.get(), "address", address.c_str());
  cJSON_AddStringToObject(j.get(), "error", failure.c_str());
  cJSON_AddNumberToObject(j.get(), "attempts", join.attempts);
  cJSON_AddBoolToObject(j.get(), "mdns", mdns_ready && !address.empty());
  const auto url = tls_ready.load() ? (mode == NetworkMode::Hotspot ? "https://192.168.4.1" : "https://note4.local") : "http://" + address;
  cJSON_AddStringToObject(j.get(), "managementUrl", address.empty() ? "" : url.c_str());
  cJSON_AddBoolToObject(j.get(), "https", tls_ready.load());
  return j;
}
void network_tick() {
  std::lock_guard<std::mutex> lock(network_mutex);
  if (!started || !accepting || mode == NetworkMode::Hotspot)
    return;
  if (join.poll(now_ms()) && esp_wifi_connect() != ESP_OK) {
    failure = "connection_start_failed";
    join.disconnected(now_ms());
  }
  if (join.failed && failure.empty())
    failure = "connection_timeout";
}
static void headers(httpd_req_t *req, bool cacheable = false) {
  httpd_resp_set_hdr(req, "Cache-Control", cacheable ? "private, max-age=31536000, immutable" : "no-store");
  httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
  httpd_resp_set_hdr(req, "Referrer-Policy", "no-referrer");
  httpd_resp_set_hdr(
      req, "Content-Security-Policy",
      "default-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'self' "
      "'unsafe-inline'; img-src 'self' data: blob:; connect-src 'self'; "
      "frame-ancestors 'none'; base-uri 'none'");
}
static esp_err_t unavailable(httpd_req_t *req) {
  httpd_resp_set_status(req, "503 Service Unavailable");
  return httpd_resp_sendstr(req, "Open management on device");
}
static esp_err_t page(httpd_req_t *req) {
  if (!management_open())
    return unavailable(req);
  char host[128] = {};
  httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host));
  const auto address = network_address();
  if (!note4::network_host_allowed(host, address, secure_request(req))) {
    if (address.empty())
      return unavailable(req);
    const auto location = secure_request(req) ? "https://note4.local/" : "http://" + address + "/";
    headers(req);
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", location.c_str());
    return httpd_resp_sendstr(req, "Open the device address");
  }
  const bool body_font = !strcmp(req->uri, NOTE4_FONT_BODY_URI);
  const bool heading_font = !strcmp(req->uri, NOTE4_FONT_HEADING_URI);
  headers(req, body_font || heading_font);
  if (body_font || heading_font) {
    httpd_resp_set_type(req, "font/woff2");
    const auto *start = body_font ? body_font_start : heading_font_start;
    const auto *end = body_font ? body_font_end : heading_font_end;
    return httpd_resp_send(req, (const char *)start, end - start);
  }
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
  return httpd_resp_send(req, (const char *)web_start, web_end - web_start);
}
#ifdef NOTE4_LOCAL_HTTPS
static esp_err_t profile(httpd_req_t *req) {
  if (!management_open()) return unavailable(req);
  headers(req);
  httpd_resp_set_type(req, "application/x-apple-aspen-config");
  httpd_resp_set_hdr(req, "Content-Disposition", "attachment; filename=note4.mobileconfig");
  return httpd_resp_send(req, (const char *)profile_start, profile_end - profile_start);
}
#endif
static esp_err_t command(httpd_req_t *req) {
  if (!management_open())
    return unavailable(req);
  char content_type[64] = {};
  httpd_req_get_hdr_value_str(req, "Content-Type", content_type,
                              sizeof(content_type));
  if (strncmp(content_type, "application/json", 16) || req->content_len < 2 ||
      req->content_len > 1024 * 1024)
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST,
                               "Invalid JSON request size/type");
  // Same-origin requests only. No CORS and no cross-site simple POSTs.
  char origin[192] = {}, host[128] = {};
  httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin));
  httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host));
  const auto rejected = note4::network_request_error(host, origin, network_address(), secure_request(req));
  if (!rejected.empty()) {
    Json detail(cJSON_CreateObject());
    cJSON_AddStringToObject(detail.get(), "error", rejected.c_str());
    cJSON_AddStringToObject(detail.get(), "host", host);
    cJSON_AddStringToObject(detail.get(), "origin", origin);
    const auto body = dump(detail.get());
    headers(req);
    httpd_resp_set_status(req, "403 Forbidden");
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, body.data(), body.size());
  }
  std::string body(req->content_len, '\0');
  size_t received = 0;
  if (!begin_transfer())
    return unavailable(req);
  while (received < body.size()) {
    int n = httpd_req_recv(req, body.data() + received, body.size() - received);
    if (n <= 0) {
      end_transfer();
      return ESP_FAIL;
    }
    received += n;
  }
  auto result = rpc(std::move(body));
  headers(req);
  httpd_resp_set_type(req, "application/json");
  auto sent = httpd_resp_send(req, result.data(), result.size());
  end_transfer();
  return sent;
}
static void dns_loop(void *) {
  int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (fd < 0) {
    dns_running = false;
    vTaskDelete(nullptr);
    return;
  }
  sockaddr_in addr = {};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(53);
  addr.sin_addr.s_addr = inet_addr("192.168.4.1");
  timeval timeout = {1, 0};
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
  if (bind(fd, (sockaddr *)&addr, sizeof(addr)) < 0) {
    close(fd);
    dns_running = false;
    vTaskDelete(nullptr);
    return;
  }
  while (started) {
    uint8_t buf[512];
    sockaddr_in from = {};
    socklen_t fromlen = sizeof(from);
    int n = recvfrom(fd, buf, sizeof(buf) - 16, 0, (sockaddr *)&from, &fromlen);
    if (n < 17 || buf[2] & 0x80 || buf[4] != 0 || buf[5] != 1)
      continue;
    int pos = 12;
    while (pos < n && buf[pos] > 0 && buf[pos] <= 63) {
      pos += buf[pos] + 1;
    }
    if (pos + 5 > n || buf[pos] != 0 || buf[pos + 1] != 0 ||
        buf[pos + 2] != 1 || buf[pos + 3] != 0 || buf[pos + 4] != 1)
      continue;
    int end = pos + 5;
    buf[2] = 0x81;
    buf[3] = 0x80;
    buf[6] = 0;
    buf[7] = 1;
    buf[8] = buf[9] = buf[10] = buf[11] = 0;
    const uint8_t answer[] = {0xc0, 0x0c, 0, 1, 0,   1,   0, 0,
                              0,    0,    0, 4, 192, 168, 4, 1};
    memcpy(buf + end, answer, sizeof(answer));
    sendto(fd, buf, end + sizeof(answer), 0, (sockaddr *)&from, fromlen);
  }
  close(fd);
  dns_running = false;
  vTaskDelete(nullptr);
}
std::string network_start(NetworkMode requested, const std::string &ssid,
                          const std::string &password,
                          const std::string &ap_password) {
  if (started)
    return "management_already_open";
  if (requested == NetworkMode::Off)
    return {};
  {
    std::lock_guard<std::mutex> lock(network_mutex);
    mode = requested;
    active_ssid = requested == NetworkMode::Hotspot ? "NOTE4-Manager" : ssid;
    address.clear();
    failure.clear();
    accepting = false;
    join = {};
  }
  if (requested != NetworkMode::Hotspot && ssid.empty()) {
    std::lock_guard<std::mutex> lock(network_mutex);
    failure = "profile_not_configured";
    return failure;
  }
  if (!initialized) {
    ESP_ERROR_CHECK(esp_netif_init());
    auto e = esp_event_loop_create_default();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE)
      return "event_loop_failed";
    ap = esp_netif_create_default_wifi_ap();
    station = esp_netif_create_default_wifi_sta();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    initialized = true;
  }
  const bool hotspot = requested == NetworkMode::Hotspot;
  if (esp_wifi_set_mode(hotspot ? WIFI_MODE_AP : WIFI_MODE_STA) != ESP_OK)
    return "wifi_mode_failed";
  wifi_config_t config = {};
  if (hotspot) {
    strcpy(reinterpret_cast<char *>(config.ap.ssid), "NOTE4-Manager");
    strncpy(reinterpret_cast<char *>(config.ap.password), ap_password.c_str(),
            sizeof(config.ap.password) - 1);
    config.ap.ssid_len = strlen("NOTE4-Manager");
    config.ap.channel = 6;
    config.ap.max_connection = 2;
    config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    config.ap.pmf_cfg.capable = true;
  } else {
    memcpy(config.sta.ssid, ssid.data(), ssid.size());
    memcpy(config.sta.password, password.data(), password.size());
    config.sta.pmf_cfg.capable = true;
    config.sta.threshold.authmode =
        password.empty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
  }
  if (esp_wifi_set_config(hotspot ? WIFI_IF_AP : WIFI_IF_STA, &config) !=
      ESP_OK)
    return "wifi_config_failed";
  {
    std::lock_guard<std::mutex> lock(network_mutex);
    mode = requested;
    active_ssid = hotspot ? "NOTE4-Manager" : ssid;
    address = hotspot ? "192.168.4.1" : "";
    failure.clear();
    accepting = false;
    join = {};
  }
  ESP_ERROR_CHECK(esp_event_handler_instance_register(
      WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, nullptr, &wifi_handler));
  ESP_ERROR_CHECK(esp_event_handler_instance_register(
      IP_EVENT, ESP_EVENT_ANY_ID, ip_event, nullptr, &ip_handler));
  started = true;
  if (esp_wifi_start() != ESP_OK) {
    network_stop();
    return "wifi_start_failed";
  }
  // Management is interactive and bounded by the existing idle/sleep owner.
  // Modem sleep otherwise delays each small TLS/TCP send on some routers.
  if (esp_wifi_set_ps(WIFI_PS_NONE) != ESP_OK) {
    network_stop();
    return "wifi_power_mode_failed";
  }
  if (mdns_init() == ESP_OK) {
    mdns_ready = true;
    if (mdns_hostname_set("note4") != ESP_OK ||
        mdns_instance_name_set("NOTE4 Manager") != ESP_OK ||
        mdns_service_add(nullptr, "_http", "_tcp", 80, nullptr, 0) != ESP_OK) {
      mdns_free();
      mdns_ready = false;
    }
  }
  if (hotspot) {
    dns_running = true;
    if (xTaskCreate(dns_loop, "note4_dns", 3072, nullptr, 3, nullptr) != pdPASS)
      dns_running = false;
  }
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.stack_size = 8192;
  cfg.max_open_sockets = 3;
  cfg.lru_purge_enable = true;
  cfg.max_uri_handlers = 8;
  cfg.recv_wait_timeout = 10;
  cfg.send_wait_timeout = 10;
  cfg.uri_match_fn = httpd_uri_match_wildcard;
  if (httpd_start(&server, &cfg) != ESP_OK) {
    network_stop();
    return "http_start_failed";
  }
  httpd_uri_t api = {};
  api.uri = "/api/v1/rpc";
  api.method = HTTP_POST;
  api.handler = command;
  httpd_uri_t root = {};
  root.uri = "/*";
  root.method = HTTP_GET;
  root.handler = page;
#ifdef NOTE4_LOCAL_HTTPS
  httpd_uri_t trust = {};
  trust.uri = "/note4.mobileconfig";
  trust.method = HTTP_GET;
  trust.handler = profile;
  if (httpd_register_uri_handler(server, &trust) != ESP_OK) {
    network_stop();
    return "profile_route_failed";
  }
  httpd_ssl_config_t tls = HTTPD_SSL_CONFIG_DEFAULT();
  tls.httpd = cfg;
  tls.httpd.ctrl_port = 32769;
  tls.httpd.stack_size = 10240;
  tls.httpd.global_user_ctx = &tls_ready;
  tls.httpd.global_user_ctx_free_fn = [](void *) {};
  tls.servercert = cert_start;
  tls.servercert_len = cert_end - cert_start;
  tls.prvtkey_pem = key_start;
  tls.prvtkey_len = key_end - key_start;
  if (httpd_ssl_start(&tls_server, &tls) != ESP_OK) {
    network_stop();
    return "https_start_failed";
  }
  if (httpd_register_uri_handler(tls_server, &api) != ESP_OK ||
      httpd_register_uri_handler(tls_server, &trust) != ESP_OK ||
      httpd_register_uri_handler(tls_server, &root) != ESP_OK) {
    network_stop();
    return "https_route_failed";
  }
  tls_ready = true;
  if (mdns_ready) mdns_service_add(nullptr, "_https", "_tcp", 443, nullptr, 0);
#endif
  if (httpd_register_uri_handler(server, &api) != ESP_OK ||
      httpd_register_uri_handler(server, &root) != ESP_OK) {
    network_stop();
    return "http_route_failed";
  }
  return {};
}
void network_stop() {
  const bool running = started.exchange(false);
  tls_ready = false;
  if (tls_server) {
    httpd_ssl_stop(tls_server);
    tls_server = nullptr;
  }
  if (server) {
    httpd_stop(server);
    server = nullptr;
  }
  if (mdns_ready) {
    mdns_free();
    mdns_ready = false;
  }
  if (running) {
    esp_wifi_stop();
    esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                          wifi_handler);
    esp_event_handler_instance_unregister(IP_EVENT, ESP_EVENT_ANY_ID,
                                          ip_handler);
  }
  while (dns_running)
    vTaskDelay(pdMS_TO_TICKS(20));
  std::lock_guard<std::mutex> lock(network_mutex);
  mode = NetworkMode::Off;
  accepting = false;
  address.clear();
  active_ssid.clear();
  failure.clear();
  join = {};
}
} // namespace manager
