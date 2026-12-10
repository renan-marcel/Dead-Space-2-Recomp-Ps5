#include "ds2_menu_theme.h"

#include <cmath>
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

namespace {
constexpr ImU32 kFrameFill = IM_COL32(0x0A, 0x1E, 0x2C, 0xD6);
constexpr ImU32 kFrameOuter = IM_COL32(0x8F, 0xCF, 0xE6, 0xFF);
constexpr ImU32 kFrameInner = IM_COL32(0x3F, 0x7A, 0x96, 0xB0);
constexpr ImU32 kSlash = IM_COL32(0xA8, 0xE6, 0xF5, 0xFF);
constexpr ImU32 kRowFill = IM_COL32(0x0A, 0x1E, 0x2C, 0x80);
constexpr ImU32 kTabSteel = IM_COL32(0x4A, 0x8F, 0xB0, 0xE6);

// Frame outline inset by `inset` px (negative grows it). Corners are 10 px, the top notch and the
// bottom-left step are 6 px deep, all at the 1080p reference scaled by `s`.
void FramePath(ImDrawList* dl, ImVec2 min, ImVec2 max, float s, float inset) {
  const float c = 10.0f * s, n = 6.0f * s;
  const float left = min.x + inset, right = max.x - inset;
  const float top = min.y + inset, bot = max.y - inset;
  const float w = max.x - min.x;
  const float x1 = min.x + 0.66f * w, x2 = x1 + 0.12f * w;  // Notch on the right third.
  const float xs = min.x + c + 24.0f * s;                   // Bottom-left step.
  dl->PathLineTo(ImVec2(left, top + c));
  dl->PathLineTo(ImVec2(left + c, top));
  dl->PathLineTo(ImVec2(x1, top));
  dl->PathLineTo(ImVec2(x1 + n, top + n));
  dl->PathLineTo(ImVec2(x2 - n, top + n));
  dl->PathLineTo(ImVec2(x2, top));
  dl->PathLineTo(ImVec2(right - c, top));
  dl->PathLineTo(ImVec2(right, top + c));
  dl->PathLineTo(ImVec2(right, bot - c));
  dl->PathLineTo(ImVec2(right - c, bot));
  dl->PathLineTo(ImVec2(xs, bot));
  dl->PathLineTo(ImVec2(xs - n, bot - n));
  dl->PathLineTo(ImVec2(left + c, bot - n));
  dl->PathLineTo(ImVec2(left, bot - n - c));
}
}  // namespace

void DrawMenuFrame(ImDrawList* dl, ImVec2 min, ImVec2 max, float s) {
  // Fill uses the plain chamfered rectangle (convex); the notch and step show in the outlines.
  ChamferPath(dl, min, max, 10.0f * s);
  dl->PathFillConvex(kFrameFill);
  for (float y = min.y + 2.0f; y < max.y - 1.0f; y += 3.0f) {
    dl->AddLine(ImVec2(min.x + 2.0f, y), ImVec2(max.x - 2.0f, y), IM_COL32(0x5F, 0xD3, 0xFF, 0x0A));
  }
  const ImU32 glow[] = {IM_COL32(0x5F, 0xD3, 0xFF, 0x14), IM_COL32(0x5F, 0xD3, 0xFF, 0x26),
                        IM_COL32(0x5F, 0xD3, 0xFF, 0x40)};
  const float widths[] = {9.0f * s, 5.0f * s, 3.0f * s};
  for (int i = 0; i < 3; ++i) {
    FramePath(dl, min, max, s, -2.0f * s);
    dl->PathStroke(glow[i], ImDrawFlags_Closed, widths[i]);
  }
  FramePath(dl, min, max, s, 0.0f);
  dl->PathStroke(kFrameOuter, ImDrawFlags_Closed, 1.5f * s);
  FramePath(dl, min, max, s, 3.0f * s);
  dl->PathStroke(kFrameInner, ImDrawFlags_Closed, 1.0f * s);
}

float DrawSlashes(ImDrawList* dl, ImVec2 origin, float height, float s, ImU32 color) {
  const float lean = height * 0.35f;
  const float step = 9.0f * s;
  for (int i = 0; i < 4; ++i) {
    const float x = origin.x + i * step;
    dl->AddLine(ImVec2(x + lean, origin.y), ImVec2(x, origin.y + height), color, 1.6f * s);
  }
  return 3.0f * step + lean;
}

void DrawTab(ImDrawList* dl, ImVec2 min, ImVec2 max, bool active, float s) {
  const float c = 6.0f * s;
  const auto outline = [&] {
    dl->PathLineTo(ImVec2(min.x, max.y));
    dl->PathLineTo(ImVec2(min.x, min.y + c));
    dl->PathLineTo(ImVec2(min.x + c, min.y));
    dl->PathLineTo(ImVec2(max.x - c, min.y));
    dl->PathLineTo(ImVec2(max.x, min.y + c));
    dl->PathLineTo(ImVec2(max.x, max.y));
  };
  if (active) {
    outline();
    dl->PathFillConvex(kSelectedFill);
    // Static cyan top line, with a faint wider band under it for the glow.
    dl->AddLine(ImVec2(min.x + c, min.y - 1.0f * s), ImVec2(max.x - c, min.y - 1.0f * s),
                IM_COL32(0x5F, 0xD3, 0xFF, 0x40), 5.0f * s);
    dl->AddLine(ImVec2(min.x + c, min.y), ImVec2(max.x - c, min.y), kSelected, 2.0f * s);
  } else {
    outline();
    dl->PathStroke(kTabSteel, 0, 1.2f * s);
  }
}

void DrawRowBand(ImDrawList* dl, ImVec2 min, ImVec2 max, bool focused, float step_x, float s) {
  if (!focused) {
    const float c = 6.0f * s;
    dl->PathLineTo(min);
    dl->PathLineTo(ImVec2(max.x, min.y));
    dl->PathLineTo(ImVec2(max.x, max.y - c));
    dl->PathLineTo(ImVec2(max.x - c, max.y));
    dl->PathLineTo(ImVec2(min.x, max.y));
    dl->PathFillConvex(kRowFill);
    return;
  }
  // The fill stays a plain rectangle (convex); the outline carries the chamfers and the step.
  dl->AddRectFilled(min, max, IM_COL32(0x5F, 0xD3, 0xFF, 0x20));
  const float cf = 8.0f * s, n = 5.0f * s;
  dl->PathLineTo(ImVec2(min.x, min.y + cf));
  dl->PathLineTo(ImVec2(min.x + cf, min.y));
  dl->PathLineTo(ImVec2(max.x, min.y));
  dl->PathLineTo(ImVec2(max.x, max.y - cf));
  dl->PathLineTo(ImVec2(max.x - cf, max.y));
  dl->PathLineTo(ImVec2(step_x + n, max.y));
  dl->PathLineTo(ImVec2(step_x, max.y - n));
  dl->PathLineTo(ImVec2(min.x, max.y - n));
  dl->PathStroke(kSelected, ImDrawFlags_Closed, 2.0f * s);
}

void DrawFocusPulse(ImDrawList* dl, ImVec2 min, ImVec2 max, float s, double time) {
  constexpr double kPi = 3.14159265358979323846;
  const float phase = static_cast<float>(std::sin(2.0 * kPi * time / 3.2));
  const float alpha = 0.23f + 0.07f * phase;  // 0.16 to 0.30.
  const float radius = (6.0f + 2.0f * phase) * s;  // 4 to 8 px at 1080p.
  for (int i = 0; i < 3; ++i) {
    const float grow = radius * (1.0f - 0.3f * static_cast<float>(i));
    const float a = alpha * (1.0f - 0.3f * static_cast<float>(i));
    const ImVec2 lo(min.x - grow, min.y - grow), hi(max.x + grow, max.y + grow);
    ChamferPath(dl, lo, hi, 6.0f * s);
    dl->PathStroke(IM_COL32(0x5F, 0xD3, 0xFF, static_cast<int>(a * 255.0f)), ImDrawFlags_Closed,
                   2.0f * s);
  }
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
