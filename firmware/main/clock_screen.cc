#include "clock_screen.h"
#include "clock_trig.h"
#include "ui_text.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
namespace manager {
std::vector<std::string> clock_lines(const ClockStyle &s, const ClockTime &t) {
  int64_t timestamp=s.format=="parked"?t.parked:s.format=="updated"?t.updated:t.now;
  char text[64];
  if(s.format=="elapsed") {
    if(!t.now || !t.parked) return {"--:--"};
    const auto minutes=std::max<int64_t>(0,t.now-t.parked)/60;
    snprintf(text,sizeof(text),"%lld:%02lld",static_cast<long long>(minutes/60),static_cast<long long>(minutes%60));
    return {text};
  }
  if(!timestamp) return {"--:--"};
  time_t local=timestamp+t.timezone*60;tm d={};gmtime_r(&local,&d);
  const char *weekdays[]={"星期日","星期一","星期二","星期三","星期四","星期五","星期六"};
  char date[20];strftime(date,sizeof(date),"%Y-%m-%d",&d);
  if(s.format=="weekday") return {weekdays[d.tm_wday]};
  if(s.format=="date") {std::vector<std::string> lines={date};if(s.show_weekday)lines.emplace_back(weekdays[d.tm_wday]);return lines;}
  if(s.hour12) snprintf(text,sizeof(text),"%02d:%02d %s",d.tm_hour%12?d.tm_hour%12:12,d.tm_min,d.tm_hour<12?"AM":"PM");
  else strftime(text,sizeof(text),"%H:%M",&d);
  std::vector<std::string> lines={text};
  if(s.format=="datetime" || s.show_date) lines.emplace_back(date);
  if(s.show_weekday) lines.emplace_back(weekdays[d.tm_wday]);
  return lines;
}
void draw_clock(ZectrixCanvas &canvas, int width, int height, const ClockStyle &s, const ClockTime &t) {
  const auto font=s.font=="fusion"?UiFont::Menu:UiFont::Body;
  const int base=font==UiFont::Menu?12:16,scale=std::max(1,(s.font_size+base/2)/base),row_height=base*scale+4;
  const auto lines=clock_lines(s,t);
  int y=0;
  if(s.style=="analog" && (s.format=="time" || s.format=="datetime") && t.now) {
    const int size=std::min(width,height-static_cast<int>(lines.size()-1)*row_height),r=size/2-3,cx=width/2,cy=size/2;
    if(r>=8) {
      auto point=[&](int degree,int length){return std::pair<int,int>{cx+static_cast<int>(std::floor((clock_trig[degree][0]*length+500000)/1000000.0)),cy-static_cast<int>(std::floor((clock_trig[degree][1]*length+500000)/1000000.0))};};
      for(int degree=0;degree<360;++degree){auto a=point(degree,r),b=point((degree+1)%360,r);canvas.Line(a.first,a.second,b.first,b.second);}
      for(int tick=0;tick<60;++tick){auto a=point(tick*6,r-2),b=point(tick*6,r-(tick%5==0?7:4));canvas.Line(a.first,a.second,b.first,b.second);}
      time_t local=t.now+t.timezone*60;tm d={};gmtime_r(&local,&d);
      auto minute=point(d.tm_min*6,static_cast<int>(std::floor(r*0.78)));
      canvas.Line(cx,cy,minute.first,minute.second);
      auto hour=point((d.tm_hour%12)*30+d.tm_min/2,static_cast<int>(std::floor(r*0.53)));
      // Follow the same Bresenham path as the thin hand and stamp a 3x3 pixel pen.
      int x0=cx,y0=cy,dx=std::abs(hour.first-cx),sx=cx<hour.first?1:-1,dy=-std::abs(hour.second-cy),sy=cy<hour.second?1:-1,err=dx+dy;
      while(true){canvas.FillRect(x0-1,y0-1,3,3,true);if(x0==hour.first&&y0==hour.second)break;int e=2*err;if(e>=dy){err+=dy;x0+=sx;}if(e<=dx){err+=dx;y0+=sy;}}
      canvas.FillRect(cx-2,cy-2,5,5,true);
    }
    y=size;
    for(size_t index=1;index<lines.size();++index){ui_text_raw(canvas,0,y,lines[index].c_str(),scale,font);y+=row_height;}
  } else for(const auto &line:lines){ui_text_raw(canvas,0,y,line.c_str(),scale,font);y+=row_height;}
}
}
