#include "power_history.h"
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>
#ifndef NOTE4_DATA_DIR
#define NOTE4_DATA_DIR "/data"
#endif
namespace manager {
namespace {
constexpr auto current = NOTE4_DATA_DIR "/power";
constexpr auto previous = NOTE4_DATA_DIR "/power.previous";
constexpr auto staged = NOTE4_DATA_DIR "/power.staged";
Json encode(const std::deque<PowerReading> &rows, uint32_t revision) {
  Json root(cJSON_CreateObject());
  cJSON_AddNumberToObject(root.get(), "schema", 1);
  cJSON_AddNumberToObject(root.get(), "revision", revision);
  auto array = cJSON_AddArrayToObject(root.get(), "samples");
  for (const auto &r : rows) {
    const double values[] = {double(r.sequence), double(r.epoch), double(r.session),
      double(r.uptime), double(r.millivolts), double(r.percent), double(r.charge),
      double(r.context), double(static_cast<int>(r.reason))};
    cJSON_AddItemToArray(array, cJSON_CreateDoubleArray(values, 9));
  }
  return root;
}
bool integer(const cJSON *v, double min, double max) {
  return cJSON_IsNumber(v) && v->valuedouble >= min && v->valuedouble <= max &&
    v->valuedouble == static_cast<int64_t>(v->valuedouble);
}
}
bool PowerHistory::load(const char *path, std::deque<PowerReading> &rows, uint32_t &revision) {
  FILE *f = fopen(path, "rb");
  if (!f) return false;
  struct stat st{};
  if (fstat(fileno(f), &st) || st.st_size < 10 || st.st_size > 96000) { fclose(f); return false; }
  std::string content(static_cast<size_t>(st.st_size), '\0');
  const bool read = fread(content.data(), 1, content.size(), f) == content.size();
  fclose(f);
  if (!read || content[8] != '\n') return false;
  for(size_t n=0;n<8;++n) if(!std::isxdigit(static_cast<unsigned char>(content[n]))) return false;
  auto crc = strtoul(content.substr(0,8).c_str(), nullptr, 16);
  if (crc != note4::crc32(reinterpret_cast<const uint8_t*>(content.data()+9), content.size()-9)) return false;
  Json root(cJSON_ParseWithLength(content.data()+9, content.size()-9));
  const auto array = field(root.get(), "samples");
  const auto rev = field(root.get(), "revision");
  if (number(root.get(), "schema") != 1 || !integer(rev,0,4294967295.0) ||
      !cJSON_IsArray(array) || cJSON_GetArraySize(array) > int(capacity)) return false;
  std::deque<PowerReading> parsed;
  uint32_t last = 0;
  cJSON *row;
  cJSON_ArrayForEach(row, array) {
    if (!cJSON_IsArray(row) || cJSON_GetArraySize(row) != 9) return false;
    const double low[] = {1,0,0,0,0,-1,0,0,0};
    const double high[] = {4294967295.0,4102444800.0,4294967295.0,4294967295.0,6000,100,6,3,3};
    double v[9];
    for (int n=0;n<9;++n) {
      auto item=cJSON_GetArrayItem(row,n);
      if (!integer(item,low[n],high[n])) return false;
      v[n]=item->valuedouble;
    }
    if (v[0] <= last || v[0] > rev->valuedouble) return false;
    last=static_cast<uint32_t>(v[0]);
    parsed.push_back({last,static_cast<int64_t>(v[1]),static_cast<uint32_t>(v[2]),
      static_cast<uint32_t>(v[3]),int(v[4]),int(v[5]),int(v[6]),int(v[7]),static_cast<PowerReason>(int(v[8]))});
  }
  revision=static_cast<uint32_t>(rev->valuedouble);
  rows=std::move(parsed);
  return true;
}
bool PowerHistory::init(bool storage_healthy) {
  readings_.clear(); revision_=0; current_valid_=false; healthy_=storage_healthy;
  if (!healthy_) return false;
  current_valid_=load(current, readings_, revision_);
  if (current_valid_ || load(previous, readings_, revision_)) return true;
  struct stat st{};
  healthy_ = stat(current,&st) != 0 && stat(previous,&st) != 0;
  return healthy_;
}
bool PowerHistory::persist(const std::deque<PowerReading> &rows, uint32_t revision) {
  if (!healthy_) return false;
  auto root=encode(rows,revision);
  const auto text=dump(root.get());
  FILE *f=fopen(staged,"wb");
  if (!f) return false;
  const auto crc=note4::crc32(reinterpret_cast<const uint8_t*>(text.data()),text.size());
  bool ok=fprintf(f,"%08x\n",unsigned(crc))==9 && fwrite(text.data(),1,text.size(),f)==text.size();
  if (fflush(f) || fsync(fileno(f))) ok=false;
  if (fclose(f)) ok=false;
  if (!ok) return false;
  // Never rotate a corrupt current file over the known-good recovered generation.
  if (current_valid_ && rename(current,previous)) return false;
  current_valid_=false;
  if (rename(staged,current)) return false;
  current_valid_=true;
  return true;
}
bool PowerHistory::append(PowerReading reading) {
  if (!healthy_ || revision_ == UINT32_MAX) return false;
  auto next=readings_;
  reading.sequence=revision_+1;
  next.push_back(reading);
  if (next.size()>capacity) next.pop_front();
  if (!persist(next,reading.sequence)) return false;
  readings_=std::move(next);revision_=reading.sequence;
  return true;
}
bool PowerHistory::clear(bool storage_healthy) {
  if (!storage_healthy) return false;
  // Explicit manager reset only. Missing files are already clear.
  for (auto path : {current,previous,staged}) {
    struct stat st{};
    if (stat(path,&st)==0 && unlink(path)) return false;
  }
  return init(true);
}
Json PowerHistory::json() const {
  auto root=encode(readings_,revision_);
  cJSON_AddBoolToObject(root.get(),"healthy",healthy_);
  cJSON_AddNumberToObject(root.get(),"capacity",capacity);
  return root;
}
}
