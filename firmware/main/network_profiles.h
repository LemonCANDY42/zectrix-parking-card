#pragma once
#include "manager.h"
namespace manager {
struct WifiProfile {
  std::string ssid, password;
};
struct NetworkProfiles {
  int revision = 0;
  WifiProfile mobile, home;
};
Json profiles_json(const NetworkProfiles &, bool secrets);
bool profiles_load(const cJSON *, NetworkProfiles &);
bool profiles_update(const NetworkProfiles &, const cJSON *, NetworkProfiles &,
                     std::string &);
} // namespace manager
