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

// Chamfered frame with outer glow and faint scanlines. `cut` is the corner cut in pixels.
void DrawPanel(ImDrawList* dl, ImVec2 min, ImVec2 max, float cut);

// Highlighted row bar with a left-pointing marker in front of it.
void DrawSelection(ImDrawList* dl, ImVec2 min, ImVec2 max);

// Settings-menu frame: navy translucent fill, a light outer line and a darker steel inner line,
// 45-degree corners, a shallow notch on the top edge (right third) and a short step near the
// bottom-left corner. `s` scales every measure from the 1080p reference.
void DrawMenuFrame(ImDrawList* dl, ImVec2 min, ImVec2 max, float s);

// Four parallel "/" slashes whose top-left is `origin`, `height` px tall. Returns the width used.
float DrawSlashes(ImDrawList* dl, ImVec2 origin, float height, float s, ImU32 color);

// Settings tab with chamfered top corners. The active tab gets a light fill and a bright top line.
void DrawTab(ImDrawList* dl, ImVec2 min, ImVec2 max, bool active, float s);

// Option row band. Unfocused rows get a dark translucent fill; the focused row gets a stronger
// outline with a step on its bottom edge at `step_x`.
void DrawRowBand(ImDrawList* dl, ImVec2 min, ImVec2 max, bool focused, float step_x, float s);

// Halo around the focused row only: a 3.2 s sine, alpha 0.16-0.30, radius 4-8 px at 1080p.
// `time` is the UI clock in seconds.
void DrawFocusPulse(ImDrawList* dl, ImVec2 min, ImVec2 max, float s, double time);

// Button glyphs for the footer, drawn as shapes so the font needs no symbol coverage.
void DrawCrossGlyph(ImDrawList* dl, ImVec2 center, float radius, ImU32 color);
void DrawCircleGlyph(ImDrawList* dl, ImVec2 center, float radius, ImU32 color);

}  // namespace ds2::theme
