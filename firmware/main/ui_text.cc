#include "ui_text.h"
#include "ui_font.h"
#include <algorithm>
#include <iterator>
#include <utility>
#include "ui_labels.h"
namespace manager {
static bool chinese = true;
void ui_set_chinese(bool value) { chinese = value; }
bool ui_chinese() { return chinese; }
std::string ui_translate(const std::string &text) {
  if (!chinese) return text;
  for (const auto &entry : ui_labels) if (text == entry.first) return entry.second;
  for (const auto &prefix : {std::pair<const char *, const char *>{"> ", "> "}, {"  ", "  "},
       {"Bluetooth: ", "蓝牙："}, {"Wi-Fi: ", "Wi-Fi: "}, {"Status: ", "状态："},
       {"Access code: ", "访问码："}, {"BLE PIN: ", "配对码："}, {"Key: ", "密码："}, {"Estimated level: ", "估算电量："}, {"Voltage: ", "电池电压："}}) {
    const std::string p = prefix.first;
    if (text.rfind(p, 0) == 0) return std::string(prefix.second) + ui_translate(text.substr(p.size()));
  }
  return text;
}
static uint32_t next(const unsigned char *&p) {
  auto first = *p++;
  if (first < 128) return first;
  int count = first >= 0xf0 ? 3 : first >= 0xe0 ? 2 : first >= 0xc2 ? 1 : 0;
  if (!count) return '?';
  uint32_t code = first & ((1u << (6-count))-1);
  while (count--) { if ((*p & 0xc0) != 0x80) return '?'; code = (code << 6) | (*p++ & 63); }
  return code;
}
static const UiGlyph &glyph_for(uint32_t code, UiFont font) {
  const auto *begin = font == UiFont::Menu ? std::begin(ui_menu_glyphs) : std::begin(ui_body_glyphs);
  const auto *end = font == UiFont::Menu ? std::end(ui_menu_glyphs) : std::end(ui_body_glyphs);
  auto glyph = std::lower_bound(begin, end, code, [](const UiGlyph &g, uint32_t value) { return g.code < value; });
  if (glyph == end || glyph->code != code)
    glyph = std::lower_bound(begin, end, uint32_t('?'), [](const UiGlyph &g, uint32_t value) { return g.code < value; });
  return *glyph;
}
int ui_text_width(const ZectrixCanvas &, const std::string &text, int scale, UiFont font) {
  if (scale < 1) return 0;
  const auto translated = ui_translate(text);
  auto p = reinterpret_cast<const unsigned char *>(translated.c_str());
  int width = 0;
  while (*p) width += glyph_for(next(p), font).width * scale;
  return width;
}
void ui_text_raw(ZectrixCanvas &canvas, int x, int y, const char *text, int scale, UiFont font) {
  if (!text || scale < 1) return;
  auto p = reinterpret_cast<const unsigned char *>(text);
  while (*p) {
    const auto &glyph = glyph_for(next(p), font);
    const int height = font == UiFont::Menu ? 12 : 16;
    for (int row=0; row<height; ++row) for (int col=0; col<glyph.width; ++col)
      if (glyph.rows[row] & (1u << (15-col))) canvas.FillRect(x+col*scale,y+row*scale,scale,scale,true);
    x += glyph.width * scale;
  }
}
void ui_text(ZectrixCanvas &canvas, int x, int y, const char *text, int scale, UiFont font) {
  if (!text) return;
  const auto translated = ui_translate(text);
  ui_text_raw(canvas,x,y,translated.c_str(),scale,font);
}
}
