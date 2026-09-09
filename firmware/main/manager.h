#pragma once
#include "cJSON.h"
#include "note4_core.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace manager {
struct JsonDelete {
  void operator()(cJSON *p) const { cJSON_Delete(p); }
};
using Json = std::unique_ptr<cJSON, JsonDelete>;
inline cJSON *field(const cJSON *j, const char *k) {
  return cJSON_GetObjectItemCaseSensitive(j, k);
}
inline std::string str(const cJSON *j, const char *k,
                       const char *fallback = "") {
  auto v = field(j, k);
  return cJSON_IsString(v) ? v->valuestring : fallback;
}
inline int number(const cJSON *j, const char *k, int fallback = 0) {
  auto v = field(j, k);
  return cJSON_IsNumber(v) ? v->valueint : fallback;
}
inline bool boolean(const cJSON *j, const char *k) {
  return cJSON_IsTrue(field(j, k));
}
std::string dump(const cJSON *);
std::string b64(const std::vector<uint8_t> &);
std::vector<uint8_t> unb64(const std::string &);
std::string token_hex(size_t bytes);

class Store {
public:
  bool init();
  cJSON *state() const { return state_.get(); }
  bool commit(cJSON *candidate, int expected, std::string &error);
  bool reset(std::string &error);
  bool healthy = true;

private:
  Json state_;
  bool current_valid_ = false;
  bool persist(const std::string &, std::string &);
};
bool validate_state(const cJSON *, std::string &error);
note4::Policy policy(const cJSON *settings, bool has_clock, const cJSON *card = nullptr);

// All persistent/device mutations are serialized by the main task.
std::string rpc(std::string request, bool encrypted_ble = false);
bool management_open();
void transport_activity();
bool begin_transfer();
void end_transfer();
void pairing_code(uint32_t code);
enum class NetworkMode { Off, Hotspot, Mobile, Home };
std::string network_start(NetworkMode mode, const std::string &ssid, const std::string &password,
                          const std::string &ap_password);
void network_stop();
void network_tick();
Json network_status();
std::string network_address();
bool network_active();
void ble_start();
bool ble_active();
std::string ble_status();
void ble_stop();
void ble_forget();
void ble_tick();
} // namespace manager
