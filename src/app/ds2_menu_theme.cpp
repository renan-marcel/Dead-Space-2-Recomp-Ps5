#include "ds2_menu_theme.h"

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace {
// Generated at configure time (cmake/ds2_embed_font.cmake): the menu text font, from
// assets/fonts/Roboto-Medium.ttf, and the title font, from fonts/DeadSpaceTitleFont.ttf.
#include "ds2_menu_font.inc"
#include "ds2_title_font.inc"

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

namespace {
ImFont* AddEmbeddedFont(ImFontAtlas* atlas, const unsigned char* data, unsigned long size,
                        float pixel_size) {
  if (!atlas) return nullptr;
  ImFontConfig config;
  config.FontDataOwnedByAtlas = false;  // Static storage.
  config.OversampleH = 2;
  config.OversampleV = 1;
  static const ImWchar kRanges[] = {0x0020, 0x00FF, 0};  // Latin-1: PT, FR and ES accents.
  return atlas->AddFontFromMemoryTTF(const_cast<unsigned char*>(data), static_cast<int>(size),
                                     pixel_size, &config, kRanges);
}
}  // namespace

ImFont* LoadMenuFont(ImFontAtlas* atlas, float pixel_size) {
  return AddEmbeddedFont(atlas, kDs2MenuFont, kDs2MenuFontSize, pixel_size);
}

ImFont* LoadTitleFont(ImFontAtlas* atlas, float pixel_size) {
  return AddEmbeddedFont(atlas, kDs2TitleFont, kDs2TitleFontSize, pixel_size);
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
constexpr ImU32 kFrameOuter = IM_COL32(0x5E, 0x8C, 0xA3, 0xFF);      // Steel blue, outer line.
constexpr ImU32 kFrameInner = IM_COL32(0x6F, 0xA3, 0xB0, 0x9A);      // Dulled cyan, inner line.
constexpr ImU32 kRowFill = IM_COL32(0x0A, 0x1E, 0x2C, 0x80);
constexpr ImU32 kRowFillFocus = IM_COL32(0x5F, 0xD3, 0xFF, 0x28);
constexpr ImU32 kRowOutline = IM_COL32(0x5E, 0x8C, 0xA3, 0x90);
constexpr ImU32 kTabSteel = IM_COL32(0x4A, 0x8F, 0xB0, 0xE6);

// Which corners of a piece are cut at 45 degrees.
struct Corners {
  bool tl, tr, br, bl;
};

// Outline of one piece, inset by `inset` px, at the 1080p reference scaled by `s`. `notch_x` (when
// >= 0) cuts a shallow trapezoid into the top edge; `step_x` (when >= 0) raises the bottom edge
// into a short step there.
void PiecePath(ImDrawList* dl, ImVec2 min, ImVec2 max, float s, float inset, Corners k,
               float notch_x, float step_x) {
  const float c = 10.0f * s, n = 6.0f * s;
  const float left = min.x + inset, right = max.x - inset;
  const float top = min.y + inset, bot = max.y - inset;
  const float w = max.x - min.x;

  if (k.tl) {
    dl->PathLineTo(ImVec2(left, top + c));
    dl->PathLineTo(ImVec2(left + c, top));
  } else {
    dl->PathLineTo(ImVec2(left, top));
  }
  if (notch_x >= 0.0f) {
    const float x1 = notch_x, x2 = notch_x + 0.12f * w;
    dl->PathLineTo(ImVec2(x1, top));
    dl->PathLineTo(ImVec2(x1 + n, top + n));
    dl->PathLineTo(ImVec2(x2 - n, top + n));
    dl->PathLineTo(ImVec2(x2, top));
  }
  if (k.tr) {
    dl->PathLineTo(ImVec2(right - c, top));
    dl->PathLineTo(ImVec2(right, top + c));
  } else {
    dl->PathLineTo(ImVec2(right, top));
  }
  if (k.br) {
    dl->PathLineTo(ImVec2(right, bot - c));
    dl->PathLineTo(ImVec2(right - c, bot));
  } else {
    dl->PathLineTo(ImVec2(right, bot));
  }
  if (step_x >= 0.0f) {
    dl->PathLineTo(ImVec2(step_x, bot));
    dl->PathLineTo(ImVec2(step_x - n, bot - n));
    dl->PathLineTo(ImVec2(left + (k.bl ? c : 0.0f), bot - n));
    if (k.bl) dl->PathLineTo(ImVec2(left, bot - n - c));
  } else if (k.bl) {
    dl->PathLineTo(ImVec2(left + c, bot));
    dl->PathLineTo(ImVec2(left, bot - c));
  } else {
    dl->PathLineTo(ImVec2(left, bot));
  }
}

// One piece of the frame: translucent fill, a steel outer line and a dulled inner line 2.5 px
// inside it. Both lines come from the same outline, so the inner one follows every chamfer, notch
// and step at the same spacing.
void DrawFramePiece(ImDrawList* dl, ImVec2 min, ImVec2 max, float s, Corners k, float notch_x,
                    float step_x, ImU32 outer, ImU32 inner) {
  PiecePath(dl, min, max, s, 0.0f, k, -1.0f, -1.0f);
  dl->PathFillConvex(kFrameFill);
  for (float y = min.y + 2.0f; y < max.y - 1.0f; y += 3.0f) {
    dl->AddLine(ImVec2(min.x + 2.0f, y), ImVec2(max.x - 2.0f, y), IM_COL32(0x5F, 0xD3, 0xFF, 0x0A));
  }
  PiecePath(dl, min, max, s, 0.0f, k, notch_x, step_x);
  dl->PathStroke(outer, ImDrawFlags_Closed, 1.5f * s);
  PiecePath(dl, min, max, s, 2.5f * s, k, notch_x, step_x);
  dl->PathStroke(inner, ImDrawFlags_Closed, 1.0f * s);
}
}  // namespace

MenuLayout DrawMenuFrame(ImDrawList* dl, ImVec2 min, ImVec2 max, float s) {
  const float header_h = 118.0f * s;
  const float footer_h = 66.0f * s;
  const float gap = 6.0f * s;  // Visible gap between header, body and footer.
  const float w = max.x - min.x;
  const float step_x = min.x + 34.0f * s;  // Short step, near the bottom-left corner.

  MenuLayout layout;
  layout.header_min = min;
  layout.header_max = ImVec2(max.x, min.y + header_h);
  layout.footer_min = ImVec2(min.x, max.y - footer_h);
  layout.footer_max = max;
  layout.body_min = ImVec2(min.x, layout.header_max.y + gap);
  layout.body_max = ImVec2(max.x, layout.footer_min.y - gap);

  // Header: title and tabs. Top corners cut, a shallow notch on the right third of its top edge.
  DrawFramePiece(dl, layout.header_min, layout.header_max, s, Corners{true, true, false, false},
                 min.x + 0.66f * w, -1.0f, kFrameOuter, kFrameInner);
  // Body: no fill and no outline. It only positions and clips the option bands, so the frozen scene
  // shows between them, in the gaps and below the last band.
  // Footer: button prompts. Bottom corners cut, with the step at the bottom-left.
  DrawFramePiece(dl, layout.footer_min, layout.footer_max, s, Corners{false, false, true, true},
                 -1.0f, step_x, kFrameOuter, kFrameInner);
  return layout;
}

void DrawTriangleGlyph(ImDrawList* dl, ImVec2 c, float r, ImU32 color) {
  dl->AddCircle(c, r, color, 0, 1.5f);
  const float k = r * 0.5f;
  dl->AddTriangle(ImVec2(c.x, c.y - k * 1.15f), ImVec2(c.x + k, c.y + k * 0.7f),
                  ImVec2(c.x - k, c.y + k * 0.7f), color, 1.8f);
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

void DrawRowBand(ImDrawList* dl, ImVec2 min, ImVec2 max, bool focused, float notch_x, float s) {
  // One silhouette for both states: diagonal cuts on the right end, and an open notch in the
  // bottom edge at the left (the scene shows through it). Only the fill and the outline change.
  const float c = 8.0f * s, n = 5.0f * s, notch_w = 16.0f * s;
  const float nl = notch_x, nr = notch_x + notch_w;
  const ImU32 fill = focused ? kRowFillFocus : kRowFill;
  // Fill, cut around the notch: the area above the notch's top edge, then the two bottom strips.
  dl->AddRectFilled(min, ImVec2(max.x, max.y - n), fill);
  dl->AddRectFilled(ImVec2(min.x, max.y - n), ImVec2(nl, max.y), fill);
  dl->AddRectFilled(ImVec2(nr, max.y - n), ImVec2(max.x, max.y), fill);

  dl->PathLineTo(ImVec2(min.x, min.y + c));
  dl->PathLineTo(ImVec2(min.x + c, min.y));
  dl->PathLineTo(ImVec2(max.x - c, min.y));
  dl->PathLineTo(ImVec2(max.x, min.y + c));
  dl->PathLineTo(ImVec2(max.x, max.y - c));
  dl->PathLineTo(ImVec2(max.x - c, max.y));
  dl->PathLineTo(ImVec2(nr, max.y));
  dl->PathLineTo(ImVec2(nr - n, max.y - n));
  dl->PathLineTo(ImVec2(nl + n, max.y - n));
  dl->PathLineTo(ImVec2(nl, max.y));
  dl->PathLineTo(ImVec2(min.x, max.y));
  dl->PathStroke(focused ? kSelected : kRowOutline, ImDrawFlags_Closed,
                 (focused ? 2.0f : 1.0f) * s);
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

void DrawInterference(ImDrawList* dl, ImVec2 clip_min, ImVec2 clip_max, float s, double time) {
  // Events come from a slot clock: one slot every 1.25 s, each with its start offset inside the slot
  // (0-0.55 s), so the gap between events is 0.7-1.8 s. Duration 60-140 ms. Nothing else depends on
  // the frame rate, and the clock is the UI clock (it keeps running while the game is paused).
  constexpr double kSlot = 1.25, kMaxOffset = 0.55;
  const auto unit = [](uint32_t v) {
    v ^= v >> 16;
    v *= 0x7feb352dU;
    v ^= v >> 15;
    v *= 0x846ca68bU;
    v ^= v >> 16;
    return static_cast<double>(v & 0xFFFFFFu) / 16777216.0;
  };
  if (time < 0.0) return;
  const double slot = std::floor(time / kSlot);
  const uint32_t key = static_cast<uint32_t>(slot);
  const double start = slot * kSlot + unit(key * 2u + 1u) * kMaxOffset;
  const double duration = 0.06 + 0.08 * unit(key * 2u + 7u);
  const double age = time - start;
  if (age < 0.0 || age >= duration) return;

  const float height = (6.0f + 8.0f * static_cast<float>(unit(key * 5u + 3u))) * s;  // 6-14 px.
  const float alpha = static_cast<float>(0.04 + 0.08 * unit(key * 7u + 5u));          // 0.04-0.12.
  const float shift = (1.0f + 2.0f * static_cast<float>(unit(key * 11u + 9u))) * s;   // 1-3 px.
  const float range = clip_max.y - clip_min.y - height;
  const float y = clip_min.y + static_cast<float>(unit(key * 3u + 11u)) * range;

  dl->PushClipRect(clip_min, clip_max, true);
  dl->AddRectFilled(ImVec2(clip_min.x + shift, y), ImVec2(clip_max.x + shift, y + height),
                    IM_COL32(0x5F, 0xD3, 0xFF, static_cast<int>(alpha * 255.0f)));
  dl->PopClipRect();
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
