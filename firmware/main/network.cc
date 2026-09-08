#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "manager.h"
#include <cstring>
#include <mutex>

namespace manager {
static httpd_handle_t server = nullptr;
static bool initialized = false;
static std::atomic<bool> started{false};
static esp_netif_t *station = nullptr, *ap = nullptr;
static std::string address = "192.168.4.1";
static std::mutex address_mutex;
static std::atomic<int> dns_socket{-1};
static std::atomic<bool> dns_running{false};
extern const uint8_t web_start[] asm("_binary_web_html_gz_start");
extern const uint8_t web_end[] asm("_binary_web_html_gz_end");
static void ip_event(void *, esp_event_base_t, int32_t id, void *data) {
  if (id == IP_EVENT_STA_GOT_IP) {
    auto event = (ip_event_got_ip_t *)data;
    char buffer[32];
    snprintf(buffer, sizeof(buffer), IPSTR, IP2STR(&event->ip_info.ip));
    std::lock_guard<std::mutex> lock(address_mutex);
    address = buffer;
  }
}
bool network_active() { return started.load(); }
std::string network_address() {
  std::lock_guard<std::mutex> lock(address_mutex);
  return address;
}
static void headers(httpd_req_t *req) {
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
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
  headers(req);
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
  return httpd_resp_send(req, (const char *)web_start, web_end - web_start);
}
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
  if (origin[0] && std::string(origin) != "http://" + std::string(host))
    return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Origin rejected");
  std::string hostname(host);
  if (hostname != "192.168.4.1" && hostname != network_address())
    return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN,
                               "Use device IP address");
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
  dns_socket = fd;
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
  dns_socket = -1;
  dns_running = false;
  vTaskDelete(nullptr);
}
std::string network_start(const std::string &ssid, const std::string &password,
                          const std::string &ap_password) {
  if (started)
    return {};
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
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                               ip_event, nullptr));
    initialized = true;
  }
  wifi_config_t ap_config = {};
  strcpy((char *)ap_config.ap.ssid, "NOTE4-Manager");
  strncpy((char *)ap_config.ap.password, ap_password.c_str(),
          sizeof(ap_config.ap.password) - 1);
  ap_config.ap.ssid_len = strlen((char *)ap_config.ap.ssid);
  ap_config.ap.channel = 6;
  ap_config.ap.max_connection = 2;
  ap_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
  ap_config.ap.pmf_cfg.capable = true;
  if (esp_wifi_set_mode(ssid.empty() ? WIFI_MODE_AP : WIFI_MODE_APSTA) !=
      ESP_OK)
    return "wifi_mode_failed";
  if (esp_wifi_set_config(WIFI_IF_AP, &ap_config) != ESP_OK)
    return "ap_config_failed";
  if (!ssid.empty()) {
    wifi_config_t sta = {};
    strncpy((char *)sta.sta.ssid, ssid.c_str(), sizeof(sta.sta.ssid));
    strncpy((char *)sta.sta.password, password.c_str(),
            sizeof(sta.sta.password));
    sta.sta.pmf_cfg.capable = true;
    if (esp_wifi_set_config(WIFI_IF_STA, &sta) != ESP_OK)
      return "sta_config_failed";
  }
  if (esp_wifi_start() != ESP_OK)
    return "wifi_start_failed";
  started = true;
  if (!ssid.empty())
    esp_wifi_connect();
  dns_running = true;
  if (xTaskCreate(dns_loop, "note4_dns", 3072, nullptr, 3, nullptr) != pdPASS)
    dns_running = false;
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.stack_size = 8192;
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
  httpd_register_uri_handler(server, &api);
  httpd_uri_t root = {};
  root.uri = "/*";
  root.method = HTTP_GET;
  root.handler = page;
  httpd_register_uri_handler(server, &root);
  return {};
}
void network_stop() {
  started = false;
  if (server) {
    httpd_stop(server);
    server = nullptr;
  }
  if (initialized)
    esp_wifi_stop();
  while (dns_running)
    vTaskDelay(pdMS_TO_TICKS(20));
  std::lock_guard<std::mutex> lock(address_mutex);
  address = "192.168.4.1";
}
} // namespace manager
