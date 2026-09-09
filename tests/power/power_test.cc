#include "power_history.h"
#include "power_policy.h"
#include "charge_status.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace manager;
int test_gpio[3]={0,0,1};
int main() {
  namespace fs=std::filesystem;
  fs::remove_all(NOTE4_DATA_DIR);fs::create_directories(NOTE4_DATA_DIR);
  PowerHistory history;assert(history.init(true));
  PowerReading r;r.epoch=1788941100;r.session=123;r.millivolts=3950;r.percent=60;
  assert(history.append(r));r.epoch+=3600;r.percent=59;assert(history.append(r));
  PowerHistory reload;assert(reload.init(true));assert(reload.revision()==2 && reload.readings().back().percent==59);
  std::ofstream(NOTE4_DATA_DIR "/power.staged")<<"torn stage";
  PowerHistory staged;assert(staged.init(true) && staged.revision()==2);
  std::ofstream(NOTE4_DATA_DIR "/power")<<"corrupt current";
  PowerHistory recovered;assert(recovered.init(true) && recovered.revision()==1);
  assert(recovered.append(r));
  std::ofstream(NOTE4_DATA_DIR "/power")<<"torn after recovery";
  PowerHistory previous;assert(previous.init(true) && previous.revision()==1);
  fs::remove(NOTE4_DATA_DIR "/power.staged");fs::create_directory(NOTE4_DATA_DIR "/power.staged");
  assert(!previous.append(r));assert(previous.revision()==1);
  fs::remove_all(NOTE4_DATA_DIR);fs::create_directories(NOTE4_DATA_DIR);
  PowerHistory ring;assert(ring.init(true));
  for(unsigned i=0;i<PowerHistory::capacity+2;++i){r.epoch++;assert(ring.append(r));}
  PowerHistory bounded;assert(bounded.init(true));assert(bounded.readings().size()==512 && bounded.readings().front().sequence==3);
  assert(bounded.clear(true));assert(bounded.revision()==0);
  ChargeStatus charge;charge.Init(2,1,0);
  assert(!charge.Get().power_present);
  test_gpio[2]=0;
  for(int t=100;t<=2000;t+=100)charge.Tick(t,3900,true);
  assert(charge.Get().charging && !charge.Get().full);
  test_gpio[2]=1;test_gpio[1]=1;
  for(int t=2100;t<=4000;t+=100)charge.Tick(t,4200,true);
  assert(charge.Get().full && !charge.Get().charging);
  const auto full_base=charge.Get().charging?LedBase::Charging:LedBase::Off;
  assert(led_brightness(full_base,LedEvent::None,0,0)==0);
  assert(led_brightness(full_base,LedEvent::Connected,700,700)==0);
  test_gpio[1]=0;
  for(int t=4100;t<=6000;t+=100)charge.Tick(t,4180,true);
  assert(!charge.Get().power_present && !charge.Get().full);
  test_gpio[2]=0;test_gpio[1]=1;
  for(int t=6100;t<=8000;t+=100)charge.Tick(t,3900,true);
  assert(charge.Get().fault);
  assert(led_brightness(LedBase::Off,LedEvent::None,0,1500)==0);
  assert(led_brightness(LedBase::Charging,LedEvent::None,0,1500)>led_brightness(LedBase::Charging,LedEvent::None,0,0));
  assert(led_brightness(LedBase::Off,LedEvent::Identify,100,100)>0);
  assert(led_brightness(LedBase::Off,LedEvent::Identify,1800,1800)==0);
  assert(led_brightness(LedBase::Off,LedEvent::Connected,700,700)==0);
  fs::remove_all(NOTE4_DATA_DIR);
  std::cout<<"Power history recovery/bounds, charger transitions and LED patterns passed\n";
}
