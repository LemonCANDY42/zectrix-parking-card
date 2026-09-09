#include "clock_screen.h"
#include "manager.h"
#include <fstream>
#include <sstream>
#include <memory>
int main() {
  std::ifstream source("tests/clock/fixtures.json");std::stringstream text;text<<source.rdbuf();
  manager::Json fixtures(cJSON_Parse(text.str().c_str()));
  cJSON *f;cJSON_ArrayForEach(f,fixtures.get()) {
    manager::ClockStyle s;s.format=manager::str(f,"format","time");s.style=manager::str(f,"clockStyle","digital");s.font=manager::str(f,"font","unifont");s.font_size=manager::number(f,"fontSize",16);s.hour12=manager::boolean(f,"hour12");s.show_date=manager::boolean(f,"showDate");s.show_weekday=manager::boolean(f,"showWeekday");
    const int w=manager::number(f,"w"),h=manager::number(f,"h");
    ZectrixCanvas canvas;canvas.Clear();
    manager::draw_clock(canvas,w,h,s,{manager::number(f,"now"),manager::number(f,"parked"),manager::number(f,"updated"),manager::number(f,"timezone")});
    std::ofstream out(".tmp/tests/clock-"+manager::str(f,"name")+".bin",std::ios::binary);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){unsigned char v=!(canvas.data()[y*50+x/8]&(0x80>>(x%8)));out.write(reinterpret_cast<char*>(&v),1);}
  }
}
