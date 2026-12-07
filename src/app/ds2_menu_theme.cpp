#include "ds2_menu_theme.h"

#include <cstddef>

namespace {
// Generated at configure time from assets/fonts/Roboto-Medium.ttf (cmake/ds2_embed_font.cmake).
#include "ds2_menu_font.inc"

void ChamferPath(ImDrawList* dl, ImVec2 a, ImVec2 b, float c) {
  dl->PathLineTo(ImVec2(a.x + c, a.y));
  dl->PathLineTo(ImVec2(b.x, a.y));
  dl->PathLineTo(ImVec2(b.x, b.y - c));
  dl->PathLineTo(ImVec2(b.x - c, b.y));
  dl->PathLineTo(ImVec2(a.x, b.y));
  dl->PathLineTo(ImVec2(a.x, a.y + c));
}
}  // namespace

namespace ds2::theme {

ImFont* LoadMenuFont(ImFontAtlas* atlas, float pixel_size) {
  if (!atlas) return nullptr;
  ImFontConfig config;
  config.FontDataOwnedByAtlas = false;  // Static storage.
  config.OversampleH = 2;
  config.OversampleV = 1;
  static const ImWchar kRanges[] = {0x0020, 0x00FF, 0};  // Latin-1: PT, FR and ES accents.
  return atlas->AddFontFromMemoryTTF(const_cast<unsigned char*>(kDs2MenuFont),
                                     static_cast<int>(kDs2MenuFontSize), pixel_size, &config,
                                     kRanges);
}

void DrawPanel(ImDrawList* dl, ImVec2 min, ImVec2 max, float cut) {
  ChamferPath(dl, min, max, cut);
  dl->PathFillConvex(kPanel);
  for (float y = min.y + 2.0f; y < max.y - 1.0f; y += 3.0f) {
    dl->AddLine(ImVec2(min.x + 2.0f, y), ImVec2(max.x - 2.0f, y), IM_COL32(0x5F, 0xD3, 0xFF, 0x0A));
  }
  // Outer glow: wide, faint strokes under the crisp frame line.
  const ImU32 glow[] = {IM_COL32(0x5F, 0xD3, 0xFF, 0x14), IM_COL32(0x5F, 0xD3, 0xFF, 0x26),
                        IM_COL32(0x5F, 0xD3, 0xFF, 0x40)};
  const float widths[] = {9.0f, 5.0f, 3.0f};
  for (int i = 0; i < 3; ++i) {
    ChamferPath(dl, min, max, cut);
    dl->PathStroke(glow[i], ImDrawFlags_Closed, widths[i]);
  }
  ChamferPath(dl, min, max, cut);
  dl->PathStroke(kLine, ImDrawFlags_Closed, 1.5f);
}

void DrawSelection(ImDrawList* dl, ImVec2 min, ImVec2 max) {
  dl->AddRectFilledMultiColor(min, max, IM_COL32(0x5F, 0xD3, 0xFF, 0x70),
                              IM_COL32(0x5F, 0xD3, 0xFF, 0x18), IM_COL32(0x5F, 0xD3, 0xFF, 0x18),
                              IM_COL32(0x5F, 0xD3, 0xFF, 0x70));
  dl->AddLine(ImVec2(min.x, min.y), ImVec2(max.x, min.y), kLineDim, 1.0f);
  dl->AddLine(ImVec2(min.x, max.y), ImVec2(max.x, max.y), kLineDim, 1.0f);
  const float h = max.y - min.y;
  const float mid = (min.y + max.y) * 0.5f;
  const float tip = min.x - h * 0.15f;
  dl->AddTriangleFilled(ImVec2(tip - h * 0.45f, mid), ImVec2(tip, mid - h * 0.3f),
                        ImVec2(tip, mid + h * 0.3f), kSelected);
}

void DrawCrossGlyph(ImDrawList* dl, ImVec2 c, float r, ImU32 color) {
  dl->AddCircle(c, r, color, 0, 1.5f);
  const float k = r * 0.45f;
  dl->AddLine(ImVec2(c.x - k, c.y - k), ImVec2(c.x + k, c.y + k), color, 2.0f);
  dl->AddLine(ImVec2(c.x - k, c.y + k), ImVec2(c.x + k, c.y - k), color, 2.0f);
}

void DrawCircleGlyph(ImDrawList* dl, ImVec2 c, float r, ImU32 color) {
  dl->AddCircle(c, r, color, 0, 1.5f);
  dl->AddCircle(c, r * 0.5f, color, 0, 2.0f);
}

}  // namespace ds2::theme
