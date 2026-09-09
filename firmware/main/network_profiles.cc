#include "network_profiles.h"
#include <climits>
#include <cmath>
namespace manager {
static bool valid(const WifiProfile &p) {
  return p.ssid.size() <= 32 && p.password.size() <= 63 &&
         (p.password.empty() || p.password.size() >= 8) &&
         (!p.ssid.empty() || p.password.empty());
}
Json profiles_json(const NetworkProfiles &p, bool secrets) {
  Json j(cJSON_CreateObject());
  cJSON_AddNumberToObject(j.get(), "revision", p.revision);
  for (const char *name : {"mobile", "home"}) {
    const auto &v = std::string(name) == "mobile" ? p.mobile : p.home;
    auto item = cJSON_AddObjectToObject(j.get(), name);
    cJSON_AddStringToObject(item, "ssid", v.ssid.c_str());
    if (secrets)
      cJSON_AddStringToObject(item, "password", v.password.c_str());
    else
      cJSON_AddBoolToObject(item, "hasPassword", !v.password.empty());
  }
  return j;
}
bool profiles_load(const cJSON *j, NetworkProfiles &out) {
  auto revision = field(j, "revision");
  if (!cJSON_IsNumber(revision) || revision->valuedouble < 0 ||
      revision->valuedouble >= INT_MAX ||
      floor(revision->valuedouble) != revision->valuedouble)
    return false;
  NetworkProfiles candidate;
  candidate.revision = revision->valueint;
  for (const char *name : {"mobile", "home"}) {
    auto v = field(j, name);
    if (!cJSON_IsObject(v) || !cJSON_IsString(field(v, "ssid")) ||
        !cJSON_IsString(field(v, "password")))
      return false;
    auto &p = std::string(name) == "mobile" ? candidate.mobile : candidate.home;
    p = {str(v, "ssid"), str(v, "password")};
    if (!valid(p))
      return false;
  }
  out = std::move(candidate);
  return true;
}
bool profiles_update(const NetworkProfiles &old, const cJSON *payload,
                     NetworkProfiles &out, std::string &error) {
  const auto revision = field(payload, "expectedRevision");
  if (!cJSON_IsNumber(revision) || revision->valuedouble != old.revision) {
    error = "network_revision_conflict";
    return false;
  }
  const auto name = str(payload, "profile");
  if (name != "mobile" && name != "home") {
    error = "network_profile_required";
    return false;
  }
  out = old;
  auto &p = name == "mobile" ? out.mobile : out.home;
  if (!cJSON_IsString(field(payload, "ssid"))) {
    error = "invalid_wifi_credentials";
    return false;
  }
  auto ssid = str(payload, "ssid");
  auto password = field(payload, "password");
  // Omission preserves the password only for the same network; empty explicitly
  // means open.
  if ((!password && ssid != p.ssid && !ssid.empty()) ||
      (password && !cJSON_IsString(password))) {
    error = "wifi_password_required";
    return false;
  }
  p = {ssid, ssid.empty() ? ""
             : password   ? str(payload, "password")
                          : p.password};
  if (!valid(p) || old.revision >= INT_MAX - 1) {
    error = "invalid_wifi_credentials";
    return false;
  }
  out.revision++;
  return true;
}
} // namespace manager
