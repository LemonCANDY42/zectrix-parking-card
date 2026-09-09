#include "network_profiles.h"
#include <cassert>
#include <iostream>
using namespace manager;
static Json json(const char *s) { return Json(cJSON_Parse(s)); }
int main() {
  NetworkProfiles p, next;
  std::string error;
  auto update = json(
      R"({"profile":"mobile","expectedRevision":0,"ssid":"Travel","password":"example-pass"})");
  assert(profiles_update(p, update.get(), next, error));
  p = next;
  assert(p.revision == 1 && p.mobile.password == "example-pass" &&
         p.home.ssid.empty());
  auto public_data = profiles_json(p, false);
  assert(field(field(public_data.get(), "mobile"), "password") == nullptr);
  assert(boolean(field(public_data.get(), "mobile"), "hasPassword"));
  assert(!profiles_update(p, update.get(), next, error) &&
         error == "network_revision_conflict");
  auto home = json(
      R"({"profile":"home","expectedRevision":1,"ssid":"House","password":"other-pass"})");
  assert(profiles_update(p, home.get(), next, error));
  p = next;
  assert(p.mobile.password == "example-pass" &&
         p.home.password == "other-pass");
  auto keep =
      json(R"({"profile":"mobile","expectedRevision":2,"ssid":"Travel"})");
  assert(profiles_update(p, keep.get(), next, error) &&
         next.mobile.password == "example-pass");
  auto wrong_network =
      json(R"({"profile":"mobile","expectedRevision":2,"ssid":"Different"})");
  assert(!profiles_update(p, wrong_network.get(), next, error) &&
         error == "wifi_password_required");
  auto open = json(
      R"({"profile":"mobile","expectedRevision":2,"ssid":"Open","password":""})");
  assert(profiles_update(p, open.get(), next, error) &&
         next.mobile.password.empty());
  auto clear = json(R"({"profile":"mobile","expectedRevision":2,"ssid":""})");
  assert(profiles_update(p, clear.get(), next, error) &&
         next.mobile.ssid.empty() && next.mobile.password.empty() &&
         next.home.ssid == "House");
  auto stored = profiles_json(p, true);
  NetworkProfiles recovered;
  assert(profiles_load(stored.get(), recovered));
  assert(recovered.revision == p.revision &&
         recovered.home.password == p.home.password &&
         recovered.mobile.ssid == p.mobile.ssid);
  cJSON_ReplaceItemInObject(stored.get(), "revision", cJSON_CreateNumber(2.5));
  assert(!profiles_load(stored.get(), recovered));
  auto invalid = json(
      R"({"profile":"mobile","expectedRevision":2,"ssid":"Travel","password":"short"})");
  assert(!profiles_update(p, invalid.get(), next, error));
  invalid = json(
      R"({"profile":"other","expectedRevision":2,"ssid":"Travel","password":"example-pass"})");
  assert(!profiles_update(p, invalid.get(), next, error));
  std::cout << "Network profile isolation, secret redaction, conflicts, "
               "persistence and credential updates passed\n";
}
