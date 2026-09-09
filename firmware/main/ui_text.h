#pragma once
#include "zectrix_canvas.h"
#include <string>
namespace manager {
enum class UiFont { Body, Menu };
void ui_set_chinese(bool chinese);
bool ui_chinese();
std::string ui_translate(const std::string &text);
int ui_text_width(const ZectrixCanvas &canvas, const std::string &text, int scale = 1, UiFont font = UiFont::Body);
void ui_text_raw(ZectrixCanvas &canvas, int x, int y, const char *text, int scale = 1, UiFont font = UiFont::Body);
void ui_text(ZectrixCanvas &canvas, int x, int y, const char *text, int scale = 1, UiFont font = UiFont::Body);
}
