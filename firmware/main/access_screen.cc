#include "access_screen.h"
#include "ui_text.h"
#include "qrcodegen.h"
#include <vector>

namespace manager {
namespace {
std::string wifi_escape(const std::string &value) {
  std::string result;
  for (char ch : value) {
    if (ch == '\\' || ch == ';' || ch == ',' || ch == '"' || ch == ':')
      result += '\\';
    result += ch;
  }
  return result;
}
void column_label(ZectrixCanvas &canvas, int x, const char *label) {
  ui_text(canvas, x + (160 - ui_text_width(canvas, label)) / 2, 116, label);
}
} // namespace

bool draw_access_qr(ZectrixCanvas &canvas, const std::string &payload,
                    int x, int y, int side) {
  // Use the pinned encoder directly: the Espressif convenience wrapper logs
  // its input text, which must never happen for a Wi-Fi credential payload.
  constexpr int version = 4;
  std::vector<uint8_t> qr(qrcodegen_BUFFER_LEN_FOR_VERSION(version));
  std::vector<uint8_t> scratch(qr.size());
  if (!qrcodegen_encodeText(payload.c_str(), scratch.data(), qr.data(),
                           qrcodegen_Ecc_MEDIUM, qrcodegen_VERSION_MIN, version,
                           qrcodegen_Mask_AUTO, true))
    return false;
  const int size = qrcodegen_getSize(qr.data());
  const int scale = side / (size + 8);
  if (scale < 2)
    return false;
  canvas.FillRect(x, y, side, side, false);
  const int inset = (side - (size + 8) * scale) / 2 + 4 * scale;
  for (int row = 0; row < size; ++row)
    for (int col = 0; col < size; ++col)
      if (qrcodegen_getModule(qr.data(), col, row))
        canvas.FillRect(x + inset + col * scale, y + inset + row * scale,
                        scale, scale, true);
  return true;
}

void draw_hotspot_access(ZectrixCanvas &canvas, const std::string &ssid,
                         const std::string &password, const std::string &url,
                         const std::string &code, const std::string &pin,
                         bool powered) {
  canvas.Clear();
  ui_text(canvas, 16, 8, "NOTE4 / HOTSPOT", 2);
  ui_text(canvas, 16, 44, ("Wi-Fi: " + ssid).c_str());
  ui_text(canvas, 16, 66, ("Key: " + password).c_str());
  ui_text(canvas, 16, 88, ("Access code: " + code).c_str());
  column_label(canvas, 16, "1. Join Wi-Fi");
  column_label(canvas, 224, "2. Open manager");
  const auto wifi = "WIFI:T:WPA;S:" + wifi_escape(ssid) + ";P:" +
                    wifi_escape(password) + ";;";
  if (!draw_access_qr(canvas, wifi, 30, 136, 132))
    ui_text(canvas, 30, 184, "Use Wi-Fi key");
  if (!draw_access_qr(canvas, url, 238, 136, 132))
    ui_text(canvas, 238, 184, "Use address");
  ui_text(canvas, 224, 68, url.c_str());
  if (!pin.empty())
    ui_text(canvas, 224, 88, ("BLE PIN: " + pin).c_str());
  ui_text(canvas, 16, 280, powered ? "Hold OK: menu / powered: stay open"
                             : "Hold OK: menu / idle: 5 min");
}
} // namespace manager
