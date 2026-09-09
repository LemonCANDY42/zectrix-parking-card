#include "manager.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace manager;
namespace fs = std::filesystem;
static void write(const char *file, const char *content) {
  std::ofstream(NOTE4_DATA_DIR "/" + std::string(file)) << content;
}
int main() {
  fs::remove_all(NOTE4_DATA_DIR);
  fs::create_directories(NOTE4_DATA_DIR);
  Store store;
  assert(store.init());
  assert(number(store.state(), "revision") == 0);
  std::string error;
  Json candidate(cJSON_Duplicate(store.state(), true));
  assert(store.commit(candidate.get(), 0, error));
  assert(number(store.state(), "revision") == 1);
  assert(!store.commit(candidate.get(), 0, error));
  assert(error == "revision_conflict");
  assert(store.commit(candidate.get(), 1, error));
  write("staged", "interrupted upload");
  Store partial;
  assert(partial.init());
  assert(number(partial.state(), "revision") == 2);
  // Crash after current -> previous, before staged -> current.
  fs::rename(NOTE4_DATA_DIR "/state", NOTE4_DATA_DIR "/previous");
  Store rotated;
  assert(rotated.init());
  assert(number(rotated.state(), "revision") == 2);
  // A corrupt current file must never replace the known-good previous
  // generation.
  write("state", "bad checksum");
  Store recovered;
  assert(recovered.init());
  assert(number(recovered.state(), "revision") == 2);
  assert(recovered.commit(candidate.get(), 2, error));
  write("state", "torn current");
  Store verifyPrevious;
  assert(verifyPrevious.init());
  assert(number(verifyPrevious.state(), "revision") == 2);
  // Failed staging is a failed save, not a new authoritative revision.
  fs::remove(NOTE4_DATA_DIR "/staged");
  fs::create_directory(NOTE4_DATA_DIR "/staged");
  assert(!verifyPrevious.commit(candidate.get(), 2, error));
  assert(number(verifyPrevious.state(), "revision") == 2);
  write("previous", "also invalid");
  Store corrupt;
  assert(!corrupt.init());
  assert(!corrupt.healthy);
  Json linked(cJSON_Duplicate(candidate.get(), true));
  Json card(cJSON_Parse(R"({"id":"dual","name":"Dual","mode":"bw","threshold":160,"dither":false,"items":[{"id":"phone","type":"phone","x":0,"y":0,"w":180,"h":32,"text":"+65 8123 4567"},{"id":"qr","type":"qr","x":0,"y":40,"w":154,"h":154,"phoneId":"phone"}]})"));
  cJSON_AddStringToObject(card.get(), "frame", b64(std::vector<uint8_t>(15000,255)).c_str());
  cJSON_AddItemToArray(field(linked.get(), "cards"), card.release());
  cJSON_ReplaceItemInObjectCaseSensitive(linked.get(), "activeId", cJSON_CreateString("dual"));
  assert(validate_state(linked.get(), error));
  auto refresh_card = cJSON_GetArrayItem(field(linked.get(), "cards"),0);
  auto global_rules = field(linked.get(), "settings");
  cJSON_ReplaceItemInObjectCaseSensitive(global_rules,"intervalSeconds",cJSON_CreateNumber(900));
  assert(policy(global_rules,true,refresh_card).interval_s==900);
  Json rules(cJSON_Parse(R"({"intervalSeconds":300,"dailyMinutes":[480],"triggerMask":23,"quietEnabled":true,"quietStart":1320,"quietEnd":420})"));
  cJSON_AddItemToObject(refresh_card,"refresh",rules.release());
  assert(validate_state(linked.get(),error));
  auto selected_policy=policy(global_rules,true,refresh_card);
  assert(selected_policy.interval_s==300 && selected_policy.has_clock && selected_policy.timezone_minutes==480 && selected_policy.daily_minutes[0]==480);
  // Effective card rules drive the production scheduler, including cross-midnight quiet hours.
  assert(note4::next_due(selected_policy,86400,86400)==86460); // 08:00 local, next clock minute.
  assert(note4::next_due(selected_policy,136800,136800)==169200); // 22:00 local -> 07:00.
  auto rule=field(refresh_card,"refresh");
  cJSON_ReplaceItemInObjectCaseSensitive(rule,"intervalSeconds",cJSON_CreateNumber(10));
  assert(!validate_state(linked.get(),error) && error=="invalid_card_refresh");
  cJSON_ReplaceItemInObjectCaseSensitive(rule,"intervalSeconds",cJSON_CreateNumber(300));
  // Store's durable encoding retains the override and old cards retain inheritance.
  fs::remove_all(NOTE4_DATA_DIR);fs::create_directories(NOTE4_DATA_DIR);Store per_card;assert(per_card.init());
  cJSON_ReplaceItemInObjectCaseSensitive(linked.get(),"revision",cJSON_CreateNumber(0));
  assert(per_card.commit(linked.get(),0,error));Store reload_rules;assert(reload_rules.init());
  assert(policy(field(reload_rules.state(),"settings"),true,cJSON_GetArrayItem(field(reload_rules.state(),"cards"),0)).interval_s==300);
  cJSON_DeleteItemFromObjectCaseSensitive(refresh_card,"refresh");
  assert(policy(global_rules,true,refresh_card).interval_s==900);
  auto items = field(cJSON_GetArrayItem(field(linked.get(), "cards"),0), "items");
  auto phone = cJSON_GetArrayItem(items,0);
  cJSON_ReplaceItemInObjectCaseSensitive(phone, "text", cJSON_CreateString("123;ext=456"));
  assert(!validate_state(linked.get(), error) && error == "invalid_linked_phone");
  cJSON_DeleteItemFromArray(items,0);
  assert(!validate_state(linked.get(), error) && error == "missing_linked_phone");
  fs::remove_all(NOTE4_DATA_DIR);
  std::cout << "Production Store recovery, revision conflict and "
               "failed-staging tests passed\n";
}
