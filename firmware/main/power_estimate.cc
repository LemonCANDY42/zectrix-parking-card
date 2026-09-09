#include "power_estimate.h"
#include <algorithm>
#include <cmath>
namespace manager {
namespace {
using Rows = std::vector<PowerReading>;
bool valid(const PowerReading &s, int64_t now) { return s.epoch >= 1700000000 && s.epoch <= now + 300; }
double quantile(std::vector<double> values, double q) {
  std::sort(values.begin(), values.end());
  const double at = (values.size()-1)*q;
  const auto lo = static_cast<size_t>(at);
  return values[lo] + (values[std::min(lo+1, values.size()-1)]-values[lo])*(at-lo);
}
PowerEstimate unavailable(PowerEstimate::Reason why) { PowerEstimate e; e.reason=why; return e; }
}
PowerEstimate runtime_estimate(const std::deque<PowerReading>& rows, int percent,
                               int64_t now, int context) {
  if(percent<0 || percent>100) return unavailable(PowerEstimate::Reason::Invalid);
  if(percent<=5) return unavailable(PowerEstimate::Reason::Low);
  std::vector<Rows> groups;
  Rows segment;
  const PowerReading *previous=nullptr;
  for(const auto &s:rows) {
    const bool usable=valid(s,now) && s.percent>=0 && s.charge==0 && s.context==context;
    const bool split=s.reason==PowerReason::ColdStart || s.reason==PowerReason::ClockChange ||
      (previous && (s.epoch<=previous->epoch || s.epoch-previous->epoch>10800 ||
                    s.context!=previous->context || s.percent-previous->percent>4));
    if(!usable || split) { if(!segment.empty()) groups.push_back(std::move(segment)); segment={}; }
    if(usable) segment.push_back(s);
    previous=&s;
  }
  if(!segment.empty()) groups.push_back(std::move(segment));
  for(auto group=groups.rbegin();group!=groups.rend();++group) {
    if(group->size()<6 || now-group->back().epoch>7*86400) continue;
    Rows data;
    for(const auto &s:*group) if(s.epoch>=group->front().epoch+3600) data.push_back(s);
    if(data.size()<6) continue;
    const double span=(data.back().epoch-data.front().epoch)/3600.0;
    if(span<6) continue;
    const auto n=data.size();
    const double first=quantile({double(data[0].percent),double(data[1].percent),double(data[2].percent)},.5);
    const double last=quantile({double(data[n-3].percent),double(data[n-2].percent),double(data[n-1].percent)},.5);
    if(first-last<3) continue;
    std::vector<double> slopes;
    for(size_t a=0;a<n;++a) for(size_t b=a+1;b<n;++b) {
      const double hours=(data[b].epoch-data[a].epoch)/3600.0;
      if(hours<span/2) continue;
      const double rate=(data[a].percent-data[b].percent)/hours;
      if(rate>0) slopes.push_back(rate);
    }
    if(slopes.size()<3) continue;
    const double rate=quantile(slopes,.5);
    const double low=std::max(rate*.35,quantile(slopes,.2)-2/span);
    const double high=std::max(rate*1.3,quantile(slopes,.8)+2/span);
    if(!std::isfinite(high) || low<=0 || high/low>8) continue;
    return {true,(percent-5)/high,(percent-5)/low,PowerEstimate::Reason::Data};
  }
  return {};
}
PowerEstimate full_estimate(const std::deque<PowerReading>& rows, int percent, int64_t now) {
  if(percent<0 || percent>100) return unavailable(PowerEstimate::Reason::Invalid);
  if(percent>=99) return unavailable(PowerEstimate::Reason::Finishing);
  struct Session { Rows rows; bool partial=false, interrupted=false; int64_t full=0; };
  std::vector<Session> sessions;
  Session *current=nullptr;
  const PowerReading *previous=nullptr;
  for(const auto &s:rows) {
    const bool boundary=!valid(s,now) || s.reason==PowerReason::ColdStart || s.reason==PowerReason::ClockChange ||
      (previous && (s.epoch<=previous->epoch || s.epoch-previous->epoch>25200));
    if(boundary && current) {current->interrupted=true;current=nullptr;}
    if(!valid(s,now)) {previous=nullptr;continue;}
    if(s.charge>=1 && s.charge<=4) {
      if(!current) {
        sessions.push_back({});current=&sessions.back();
        current->partial=boundary || !previous || previous->charge!=0 || s.charge==4;
      }
      current->rows.push_back(s);
      if(s.charge==4 && !current->full) current->full=s.epoch;
    } else if(current) {
      if(s.charge!=0) current->interrupted=true;
      current=nullptr;
    }
    previous=&s;
  }
  std::vector<double> durations;
  for(const auto &session:sessions) {
    if(session.partial || session.interrupted || !session.full || session.rows.size()<3) continue;
    Rows data;
    for(const auto &s:session.rows) if(s.percent>=0 && s.epoch<=session.full) data.push_back(s);
    for(size_t n=1;n<data.size();++n) {
      const auto &a=data[n-1], &b=data[n];
      if(a.percent<=percent && b.percent>percent && b.percent>a.percent) {
        const double at=a.epoch+double(b.epoch-a.epoch)*(percent-a.percent)/(b.percent-a.percent);
        const double hours=(session.full-at)/3600;
        if(hours>0) durations.push_back(hours);
        break;
      }
    }
  }
  if(durations.size()<2) return {};
  return {true,quantile(durations,.2)*.8,quantile(durations,.8)*1.25,PowerEstimate::Reason::Data};
}
}
