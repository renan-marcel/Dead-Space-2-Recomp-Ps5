#pragma once
// Drawing helpers for the in-game settings menu: a cyan holographic look (chamfered frames,
// glow, scanlines, a bright selection bar with a left marker) drawn with ImDrawList. Original
// artwork in the spirit of the game's front-end; no game assets are used.

#include <imgui.h>

namespace ds2::theme {

// Palette (docs/superpowers/specs/2026-12-07-ps5-settings-menu-design.md).
inline constexpr ImU32 kPanel = IM_COL32(0x0E, 0x2A, 0x36, 0xCC);
inline constexpr ImU32 kLine = IM_COL32(0x5F, 0xD3, 0xFF, 0xFF);
inline constexpr ImU32 kLineDim = IM_COL32(0x5F, 0xD3, 0xFF, 0x80);
inline constexpr ImU32 kText = IM_COL32(0x5F, 0xD3, 0xFF, 0xFF);
inline constexpr ImU32 kTextDim = IM_COL32(0x5F, 0xD3, 0xFF, 0x99);
inline constexpr ImU32 kSelected = IM_COL32(0xBD, 0xF3, 0xFF, 0xFF);
inline constexpr ImU32 kSelectedFill = IM_COL32(0x5F, 0xD3, 0xFF, 0x40);
inline constexpr ImU32 kTag = IM_COL32(0xFF, 0xB8, 0x4D, 0xE6);
inline constexpr ImU32 kSlash = IM_COL32(0xA8, 0xE6, 0xF5, 0xFF);

// Adds the bundled menu font (Roboto Medium, Apache 2.0) to the atlas at `pixel_size`.
// Returns nullptr if it cannot be added.
ImFont* LoadMenuFont(ImFontAtlas* atlas, float pixel_size);

// Adds the title font (fonts/DeadSpaceTitleFont.ttf, embedded) at `pixel_size`. Returns nullptr if
// it cannot be added; the menu then draws the title with the menu font.
ImFont* LoadTitleFont(ImFontAtlas* atlas, float pixel_size);

// Chamfered frame with outer glow and faint scanlines. `cut` is the corner cut in pixels.
void DrawPanel(ImDrawList* dl, ImVec2 min, ImVec2 max, float cut);

// Highlighted row bar with a left-pointing marker in front of it.
void DrawSelection(ImDrawList* dl, ImVec2 min, ImVec2 max);

// Where the three separate pieces of the settings frame sit: header (title and tabs), body (option
// bands) and footer (button prompts). Gaps of 6 px (1080p) separate them.
struct MenuLayout {
  ImVec2 header_min, header_max;
  ImVec2 body_min, body_max;
  ImVec2 footer_min, footer_max;
};

// Settings-menu frame, drawn as three pieces. Each piece has a translucent navy fill, a steel outer
// line and a dulled inner line 2.5 px inside it, all with 45-degree corners. The header has a
// shallow notch on the top edge (right third); the footer has a short step at the bottom-left.
// `s` scales every measure from the 1080p reference.
MenuLayout DrawMenuFrame(ImDrawList* dl, ImVec2 min, ImVec2 max, float s);

// Four parallel "/" slashes whose top-left is `origin`, `height` px tall. Returns the width used.
float DrawSlashes(ImDrawList* dl, ImVec2 origin, float height, float s, ImU32 color);

// Settings tab with chamfered top corners. The active tab gets a light fill and a bright top line.
void DrawTab(ImDrawList* dl, ImVec2 min, ImVec2 max, bool active, float s);

// Option row band with one silhouette for both states: diagonal cuts on the right end and an open
// notch in the bottom edge at `notch_x` (the scene shows through it). Focus changes only the fill
// and the outline.
void DrawRowBand(ImDrawList* dl, ImVec2 min, ImVec2 max, bool focused, float notch_x, float s);

// Halo around the focused row only: a 3.2 s sine, alpha 0.16-0.30, radius 4-8 px at 1080p.
// `time` is the UI clock in seconds.
void DrawFocusPulse(ImDrawList* dl, ImVec2 min, ImVec2 max, float s, double time);

// Horizontal interference: one translucent band (6-14 px, alpha 0.04-0.12, shifted 1-3 px) in
// short events of 60-140 ms, with 0.7-1.8 s between events. Clipped to [clip_min, clip_max].
// `time` is the UI clock in seconds.
void DrawInterference(ImDrawList* dl, ImVec2 clip_min, ImVec2 clip_max, float s, double time);

// Button glyphs for the footer, drawn as shapes so the font needs no symbol coverage.
void DrawCrossGlyph(ImDrawList* dl, ImVec2 center, float radius, ImU32 color);
void DrawCircleGlyph(ImDrawList* dl, ImVec2 center, float radius, ImU32 color);
// Triangle button glyph (PlayStation triangle, the XInput Y button).
void DrawTriangleGlyph(ImDrawList* dl, ImVec2 center, float radius, ImU32 color);

}  // namespace ds2::theme
