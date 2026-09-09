#include "ui_text.h"
#include <cassert>
#include <fstream>
#include <string>
using namespace manager;
int main() {
  ZectrixCanvas canvas;
  const char *entries[] = {"Bluetooth management", "Wi-Fi + Web management", "Return to card", "Sleep now", "Power off (keep image)", "Clear ghosting", "Hardware checks", "Device settings"};
  for (bool chinese : {true, false}) {
    ui_set_chinese(chinese);
    canvas.Clear();
    ui_text(canvas,16,14,"NOTE4 / MANAGER",2,UiFont::Menu);
    assert(ui_text_width(canvas,"NOTE4 / MANAGER",2,UiFont::Menu)<=368);
    canvas.Line(16,51,384,51);
    for (int i=0;i<8;++i) {
      const std::string line=std::string(i==0 ? "> " : "  ")+entries[i];
      assert(ui_text_width(canvas,line,2,UiFont::Menu)<=368);
      assert(60+i*29+24<=300);
      ui_text(canvas,16,60+i*29,line.c_str(),2,UiFont::Menu);
    }
    std::ofstream out(chinese ? ".tmp/tests/menu-zh.pgm" : ".tmp/tests/menu-en.pgm",std::ios::binary);
    out<<"P5\n400 300\n255\n";
    for(int y=0;y<300;++y)for(int x=0;x<400;++x){unsigned char p=(canvas.data()[y*50+x/8]&(0x80>>(x%8)))?255:0;out.write(reinterpret_cast<char*>(&p),1);}
    for (auto line : {"Hold OK: menu / powered: stay open", "Idle 5 min / powered: stay open", "Router Wi-Fi must use 2.4 GHz"})
      assert(ui_text_width(canvas,line)<=368);
  }
  ui_set_chinese(false);
  assert(ui_text_width(canvas,"A中g")==32);
  assert(ui_text_width(canvas,"\xf0\x9f\x98\x80")==ui_text_width(canvas,"?"));
  assert(ui_text_width(canvas,"A",0)==0);
  for (auto font : {UiFont::Body,UiFont::Menu}) {
    canvas.Clear();
    ui_text(canvas,0,0,"Agjy中",2,font);
    const int width=ui_text_width(canvas,"Agjy中",2,font);
    const int height=font==UiFont::Menu?24:32;
    bool ink=false;
    for(int y=0;y<300;++y)for(int x=0;x<400;++x)if(!(canvas.data()[y*50+x/8]&(0x80>>(x%8)))){ink=true;assert(x<width && y<height);}
    assert(ink);
  }
}
