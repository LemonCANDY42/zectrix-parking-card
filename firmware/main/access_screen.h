#pragma once
#include "zectrix_canvas.h"
#include <string>
namespace manager {
bool draw_access_qr(ZectrixCanvas &canvas, const std::string &payload,
                    int x, int y, int side);
void draw_hotspot_access(ZectrixCanvas &canvas, const std::string &ssid,
                         const std::string &password, const std::string &url,
                         const std::string &code, const std::string &pin,
                         bool powered);
} // namespace manager
