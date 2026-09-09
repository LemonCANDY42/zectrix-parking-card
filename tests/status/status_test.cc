#include "power_estimate.h"
#include "status_overlay.h"
#include "ui_text.h"
#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace manager;
int main() {
  std::ifstream input("tests/fixtures/power-estimates.json");
  const std::string data{std::istreambuf_iterator<char>(input),{}};
  Json fixtures(cJSON_Parse(data.c_str()));assert(fixtures);
  cJSON *test;
  cJSON_ArrayForEach(test,fixtures.get()) {
    std::deque<PowerReading> rows;
    cJSON *item;
    cJSON_ArrayForEach(item,field(test,"samples")) {
      PowerReading r;r.sequence=number(item,"id");r.epoch=number(item,"at");
      r.session=number(item,"boot");r.uptime=number(item,"uptime");r.millivolts=number(item,"mv");
      r.percent=number(item,"percent");r.charge=number(item,"charge");r.context=number(item,"context");
      r.reason=PowerReason(number(item,"reason"));rows.push_back(r);
    }
    const auto e=str(test,"kind")=="runtime"?
      runtime_estimate(rows,number(test,"percent"),number(test,"now"),number(test,"context")):
      full_estimate(rows,number(test,"percent"),number(test,"now"));
    assert(e.available==boolean(test,"available"));
    if(e.available) {
      assert(std::abs(e.low_hours-field(test,"low")->valuedouble)<1e-9);
      assert(std::abs(e.high_hours-field(test,"high")->valuedouble)<1e-9);
    }
    if(str(test,"name")=="stable") {
      assert(!runtime_estimate(rows,77,number(test,"now"),1).available);
      assert(!runtime_estimate(rows,77,number(test,"now")+8*86400,0).available);
      assert(!runtime_estimate(rows,-1,number(test,"now"),0).available);
    }
  }
  for(bool chinese:{false,true}) for(int bytes:{15000,60000}) {
    ui_set_chinese(chinese);
    std::vector<uint8_t> original(bytes);
    for(int n=0;n<bytes;++n)original[n]=uint8_t(n*31);
    auto frame=original;
    StatusOverlay view;view.percent=74;view.charge=2;view.woke=true;view.estimate=ui_translate("Full: ")+"1-2h";
    assert(composite_status_overlay(frame,view));
    bool changed=false;
    for(int y=0;y<300;++y) for(int x=0;x<400;++x) {
      const bool inside=x>=StatusOverlay::x && x<StatusOverlay::x+StatusOverlay::width &&
        y>=StatusOverlay::y && y<StatusOverlay::y+StatusOverlay::height;
      const int index=bytes==15000?y*50+x/8:y*200+x/2;
      const int shift=bytes==15000?7-x%8:(x%2?0:4);
      const int mask=bytes==15000?1:15;
      if(!inside)assert(((frame[index]>>shift)&mask)==((original[index]>>shift)&mask));
      else if(frame[index]!=original[index])changed=true;
    }
    assert(changed);
  }
  std::vector<uint8_t> invalid(100);assert(!composite_status_overlay(invalid,{}));
  ui_set_chinese(true);
  StatusOverlay view;view.percent=83;view.charge=0;view.woke=true;
  view.estimate=ui_translate("Left: ")+ui_translate("No data");
  std::vector<uint8_t> blank(15000,255);assert(composite_status_overlay(blank,view));
  std::ofstream image(".tmp/tests/status-overlay.pbm",std::ios::binary);image<<"P4\n400 300\n";
  for(auto value:blank)image.put(char(~value));
  std::cout<<"Forecast parity, observation gates and B/W + gray overlay bounds passed\n";
}
