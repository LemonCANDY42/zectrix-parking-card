#include "status_overlay.h"
#include "ui_text.h"
#include <algorithm>
#include <memory>
#include <new>
namespace manager {
void draw_status_overlay(ZectrixCanvas &c, const StatusOverlay &s) {
  constexpr int x=StatusOverlay::x,y=StatusOverlay::y;
  c.FillRect(x,y,StatusOverlay::width,StatusOverlay::height,false);
  c.Rect(x,y,StatusOverlay::width,StatusOverlay::height);
  c.Rect(x+9,y+11,24,13);c.FillRect(x+33,y+15,3,5,true);
  if(s.percent>=0)c.FillRect(x+12,y+14,18*std::clamp(s.percent,0,100)/100,7,true);
  const auto percent=s.percent<0?"--%":std::to_string(s.percent)+"%";
  ui_text_raw(c,x+42,y+8,percent.c_str());
  const char *power=s.charge==4?"Full":s.charge==5?"No battery":s.charge==6?"Fault":s.charge?"Charging":"Battery";
  ui_text(c,x+87,y+11,power,1,UiFont::Menu);
  ui_text(c,x+9,y+29,s.woke?"Woke from sleep":s.powered_idle?"Power standby":"Awake now");
  ui_text_raw(c,x+9,y+49,s.estimate.c_str());
  // Wi-Fi bars, Bluetooth rune, scheduled-refresh clock, speaker. A slash
  // means inactive/muted; the snapshot never claims a live sleep state.
  const int top=y+70;
  for(int i=0;i<3;++i)c.FillRect(x+11+i*5,top+9-i*3,3,3+i*3,true);
  if(!s.wifi)c.Line(x+9,top,x+28,top+12);
  const int bx=x+48;
  c.Line(bx+5,top,bx+5,top+12);c.Line(bx+5,top,bx+11,top+4);
  c.Line(bx+11,top+4,bx,top+11);c.Line(bx+5,top+12,bx+11,top+8);c.Line(bx+11,top+8,bx,top+1);
  if(!s.bluetooth)c.Line(bx-2,top,bx+13,top+12);
  const int cx=x+82;
  c.Rect(cx,top,13,13);c.Line(cx+6,top+2,cx+6,top+6);c.Line(cx+6,top+6,cx+10,top+6);
  if(!s.scheduled)c.Line(cx-1,top,cx+13,top+12);
  const int sx=x+116;
  c.Rect(sx,top+4,4,5);c.Line(sx+4,top+4,sx+9,top);c.Line(sx+9,top,sx+9,top+12);c.Line(sx+9,top+12,sx+4,top+8);
  if(s.muted)c.Line(sx-1,top,sx+14,top+12);
  else {c.Line(sx+12,top+3,sx+14,top+5);c.Line(sx+14,top+5,sx+14,top+7);c.Line(sx+14,top+7,sx+12,top+9);}
}
bool composite_status_overlay(std::vector<uint8_t> &frame, const StatusOverlay &s) {
  if(frame.size()!=15000 && frame.size()!=60000)return false;
  std::unique_ptr<ZectrixCanvas> canvas(new(std::nothrow) ZectrixCanvas);
  if(!canvas)return false;
  canvas->Clear();draw_status_overlay(*canvas,s);
  for(int y=StatusOverlay::y;y<StatusOverlay::y+StatusOverlay::height;++y)
    for(int x=StatusOverlay::x;x<StatusOverlay::x+StatusOverlay::width;++x) {
      const bool white=canvas->data()[y*50+x/8]&(0x80>>(x%8));
      if(frame.size()==15000) {
        auto &pixel=frame[y*50+x/8];const auto mask=uint8_t(0x80>>(x%8));
        pixel=white ? pixel|mask : pixel&~mask;
      } else {
        auto &pixel=frame[y*200+x/2];const int shift=(x%2)?0:4;
        pixel=(pixel&~(15<<shift))|((white?15:0)<<shift);
      }
    }
  return true;
}
}
