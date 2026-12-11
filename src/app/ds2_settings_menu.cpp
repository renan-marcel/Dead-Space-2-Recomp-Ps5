#include "ds2_settings_menu.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui.h>

#include <rex/cvar.h>
#include <rex/input/input.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/system/achievement_manager.h>
#include <rex/system/kernel_state.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/overlay/achievement_icon_cache.h>

#include "ds2_achievement_list.h"
#include "ds2_menu_theme.h"
#include "ds2_settings_cvars.h"
#include "ds2_settings_rows.h"
#include "ds2_settings_strings.h"

namespace ds2 {
namespace {

using settings::Kind;
using settings::Row;

constexpr auto kPollInterval = std::chrono::milliseconds(16);
constexpr double kNoticeSeconds = 4.0;

uint64_t NowMs() {
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now().time_since_epoch())
                                   .count());
}

std::string CurrentValue(const Row& row) {
  return row.cvar.empty() ? std::string() : rex::cvar::GetFlagByName(row.cvar);
}

bool CvarExists(std::string_view name) {
  return rex::cvar::GetFlagInfo(name) != nullptr;
}

std::vector<menu::RowRef> VisibleRows() {
  const std::string upscaler = rex::cvar::GetFlagByName("present_effect");
  std::vector<menu::RowRef> refs;
  for (const Row& r : settings::Rows()) {
    refs.push_back({static_cast<int>(r.tab),
                    settings::RowAvailable(r, CvarExists) && settings::RowVisible(r, upscaler)});
  }
  return refs;
}

// Tabs this build shows: the Textures tab needs the SDK's custom texture cvars.
std::array<bool, settings::kTabCount> AvailableTabs() {
  std::array<bool, settings::kTabCount> available{};
  for (int t = 0; t < settings::kTabCount; ++t) {
    available[t] = settings::TabAvailable(static_cast<settings::Tab>(t), CvarExists);
  }
  return available;
}

// Writes the menu's settings to `path` through a temporary file, so a crash mid-write never
// leaves a truncated override behind.
bool SaveMenuSettings(const std::filesystem::path& path) {
  const auto get = [](std::string_view name) -> std::optional<std::string> {
    if (!CvarExists(name)) return std::nullopt;
    return rex::cvar::GetFlagByName(name);
  };
  const std::string toml =
      std::string("# Written by the in-game settings menu (docs/PS5-SETTINGS.md); loaded on top "
                  "of the title's ds2.toml.\n") +
      settings::SerializeRows(settings::Rows(), get);
  std::filesystem::path tmp = path;
  tmp += ".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << toml;
    out.flush();
    if (!out) return false;
  }
  std::error_code ec;
  std::filesystem::rename(tmp, path, ec);
  if (ec) {
    std::filesystem::remove(path, ec);
    std::filesystem::rename(tmp, path, ec);
  }
  return !ec;
}

std::string DisplayValue(const Row& row, std::string_view lang, bool overlay_visible) {
  const std::string value = CurrentValue(row);
  switch (row.kind) {
    case Kind::kBool:
      return std::string(settings::Text(value == "true" ? "on" : "off", lang));
    case Kind::kIntRange:
      if (row.cvar == "resolution_scale") return value + "x";
      return value + "%";
    case Kind::kAction:
      return std::string(settings::Text(overlay_visible ? "action_hide" : "action_show", lang));
    case Kind::kList: {
      const int i = settings::ChoiceIndex(row, value);
      if (i < 0) return value.empty() ? std::string("-") : value;
      const auto& choice = row.choices[i];
      return std::string(choice.label_id.empty() ? choice.value
                                                 : settings::Text(choice.label_id, lang));
    }
  }
  return value;
}

ImVec2 TextSize(ImFont* font, float size, std::string_view text) {
  return font->CalcTextSizeA(size, 1e9f, 0.0f, text.data(), text.data() + text.size());
}

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, std::string_view s) {
  dl->AddText(font, size, pos, color, s.data(), s.data() + s.size());
}

// Short-lived notice shown after the menu closes with changes that need a restart.
class RestartNoticeDialog final : public rex::ui::ImGuiDialog {
 public:
  RestartNoticeDialog(rex::ui::ImGuiDrawer* drawer, ImFont* font, std::string text)
      : ImGuiDialog(drawer), font_(font), text_(std::move(text)) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (start_ < 0) start_ = ImGui::GetTime();
    if (ImGui::GetTime() - start_ > kNoticeSeconds) {
      Close();
      return;
    }
    ImFont* font = font_ ? font_ : ImGui::GetFont();
    const float s = io.DisplaySize.y / 1080.0f;
    const float size = 26.0f * s;
    const ImVec2 ts = TextSize(font, size, text_);
    const ImVec2 min(io.DisplaySize.x * 0.5f - ts.x * 0.5f - 32.0f * s,
                     io.DisplaySize.y * 0.82f);
    const ImVec2 max(min.x + ts.x + 64.0f * s, min.y + ts.y + 28.0f * s);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    theme::DrawPanel(dl, min, max, 10.0f * s);
    Text(dl, font, size, ImVec2(min.x + 32.0f * s, min.y + 14.0f * s), theme::kText, text_);
  }

 private:
  ImFont* font_;
  std::string text_;
  double start_ = -1.0;
};

}  // namespace

class SettingsMenuDialog final : public rex::ui::ImGuiDialog {
 public:
  SettingsMenuDialog(rex::ui::ImGuiDrawer* drawer, SettingsMenu* menu)
      : ImGuiDialog(drawer), menu_(menu) {}
  void RequestClose() { Close(); }

 protected:
  void OnDraw(ImGuiIO&) override { menu_->Draw(); }
  void OnClose() override { menu_->DialogClosed(); }

 private:
  SettingsMenu* menu_;
};

// The unlock callback runs on the game thread. It holds this object, not the menu, and posts a
// refresh to the UI thread. Stop() clears `alive`, so a refresh queued before Stop() does nothing.
struct AchievementsListener {
  std::atomic<bool> alive{true};
  SettingsMenu* menu = nullptr;  // Used on the UI thread, only while alive.
  std::function<void(std::function<void()>)> post_to_ui;
};

SettingsMenu::SettingsMenu(Host host) : host_(std::move(host)) {}

SettingsMenu::~SettingsMenu() {
  Stop();
}

void SettingsMenu::Start() {
  if (!host_.input || poller_.joinable()) return;
  // Runs on the guest's pad reads under the InputSystem lock, so gate_ has a single caller.
  host_.input->SetStateFilter([this](uint32_t, rex::input::X_INPUT_STATE& state) {
    const bool open = open_.load(std::memory_order_acquire);
    const uint16_t buttons = gate_.Filter(uint16_t(state.gamepad.buttons), open);
    if (open) {
      state.gamepad = {};
    } else {
      state.gamepad.buttons = buttons;
    }
  });
  stop_ = false;
  poller_ = std::thread([this] { PollLoop(); });
  RegisterAchievementsListener();
  REXLOG_INFO("DS2_SETTINGS_MENU ready (touchpad + Options), saving to {}",
              host_.save_path.string());
}

void SettingsMenu::Stop() {
  UnregisterAchievementsListener();
  if (!poller_.joinable()) return;
  stop_ = true;
  poller_.join();
  if (host_.input) host_.input->SetStateFilter(nullptr);
}

void SettingsMenu::PollLoop() {
  menu::InputModel model;
  while (!stop_.load(std::memory_order_acquire)) {
    rex::input::X_INPUT_STATE state{};
    uint16_t buttons = 0;
    if (host_.input->GetUnfilteredState(0, &state) == 0) {
      buttons = uint16_t(state.gamepad.buttons);
    }
    const bool open = open_.load(std::memory_order_acquire);
    for (menu::Action a : model.Tick(buttons, NowMs(), open)) {
      if (a == menu::Action::kToggle) {
        // Flip input suppression now; the dialog follows on the UI thread.
        open_.store(!open, std::memory_order_release);
        host_.post_to_ui([this, opening = !open] {
          if (opening) {
            OpenOnUiThread();
          } else {
            CloseOnUiThread();
          }
        });
      } else if (open) {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        queue_.push_back(a);
      }
    }
    std::this_thread::sleep_for(kPollInterval);
  }
}

void SettingsMenu::OpenOnUiThread() {
  if (dialog_ || !host_.drawer) return;
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    queue_.clear();
  }
  RefreshAchievements();
  dialog_ = new SettingsMenuDialog(host_.drawer, this);  // Deletes itself when closed.
  SyncCursor();
  REXLOG_INFO("DS2_SETTINGS_MENU open");
}

void SettingsMenu::RegisterAchievementsListener() {
  ach_kernel_ = rex::system::kernel_state();
  if (!ach_kernel_ || ach_listener_) return;
  auto listener = std::make_shared<AchievementsListener>();
  listener->menu = this;
  listener->post_to_ui = host_.post_to_ui;
  ach_listener_ = listener;
  ach_handle_ = ach_kernel_->achievements().RegisterUnlockCallback(
      [listener](const rex::system::AchievementEvent&) {
        if (!listener->alive.load(std::memory_order_acquire) || !listener->post_to_ui) return;
        listener->post_to_ui([listener] {
          if (listener->alive.load(std::memory_order_acquire) && listener->menu) {
            listener->menu->RefreshAchievements();
          }
        });
      });
}

void SettingsMenu::UnregisterAchievementsListener() {
  if (ach_listener_) ach_listener_->alive.store(false, std::memory_order_release);
  if (ach_kernel_ && ach_handle_ != 0) ach_kernel_->achievements().UnregisterCallback(ach_handle_);
  ach_handle_ = 0;
  ach_listener_.reset();
  ach_icons_.reset();  // Its textures belong to the immediate drawer, which outlives the menu.
}

rex::ui::ImmediateTexture* SettingsMenu::AchievementIcon(size_t index) {
  if (index >= ach_infos_.size() || !host_.immediate_drawer || !host_.runtime) return nullptr;
  if (!ach_icons_) {
    ach_icons_ = std::make_unique<rex::ui::AchievementIconCache>(host_.immediate_drawer,
                                                                 host_.runtime);
  }
  return ach_icons_->GetIcon(ach_infos_[index]);
}

// Copies the game's catalog and unlock state into ach_lines_. Reads the manager under its own lock
// and runs on the UI thread only. Called on open and after each unlock event.
void SettingsMenu::RefreshAchievements() {
  ach_lines_.clear();
  ach_infos_.clear();
  if (ach_kernel_) {
    rex::system::AchievementManager& manager = ach_kernel_->achievements();
    ach_infos_ = manager.ListAchievements();
    std::vector<achievements::CatalogEntry> catalog;
    for (const rex::system::AchievementInfo& info : ach_infos_) {
      achievements::CatalogEntry e;
      e.id = info.id;
      e.label = info.label;
      e.description = info.description;
      e.unachieved_description = info.unachieved_description;
      e.gamerscore = info.gamerscore;
      catalog.push_back(std::move(e));
    }
    const std::string lang = settings::MenuLanguage();
    ach_lines_ = achievements::BuildLines(
        catalog, [&manager](uint32_t id) { return manager.IsUnlocked(id); },
        [&manager](uint32_t id) { return manager.GetUnlockTime(id); },
        std::string(settings::Text("ach_untitled", lang)));
  }
  const int count = static_cast<int>(ach_lines_.size());
  ach_cursor_ = count == 0 ? 0 : std::clamp(ach_cursor_, 0, count - 1);
}

void SettingsMenu::CloseOnUiThread() {
  if (dialog_) dialog_->RequestClose();
}

void SettingsMenu::DialogClosed() {
  dialog_ = nullptr;
  open_.store(false, std::memory_order_release);
  REXLOG_INFO("DS2_SETTINGS_MENU closed (restart_pending={})", restart_pending_);
  if (restart_pending_ && host_.drawer) {
    const std::string lang = settings::MenuLanguage();
    new RestartNoticeDialog(host_.drawer, host_.font,
                            std::string(settings::Text("restart_notice", lang)));
  }
  restart_pending_ = false;
}

void SettingsMenu::SyncCursor() {
  const auto available = AvailableTabs();
  if (!available[tab_]) tab_ = menu::StepTab(available, tab_, +1);
  const auto refs = VisibleRows();
  if (row_ < 0 || row_ >= static_cast<int>(refs.size()) || refs[row_].tab != tab_ ||
      !refs[row_].visible) {
    row_ = menu::FirstVisibleRow(refs, tab_);
  }
}

void SettingsMenu::Apply(menu::Action action) {
  // The achievements list has its own cursor: up and down move through it, not through rows.
  if (tab_ == static_cast<int>(settings::Tab::kAchievements) &&
      (action == menu::Action::kUp || action == menu::Action::kDown)) {
    const int count = static_cast<int>(ach_lines_.size());
    if (count > 0) {
      ach_cursor_ = std::clamp(ach_cursor_ + (action == menu::Action::kDown ? 1 : -1), 0, count - 1);
    }
    return;
  }
  const auto refs = VisibleRows();
  switch (action) {
    case menu::Action::kTabPrev:
    case menu::Action::kTabNext:
      tab_ = menu::StepTab(AvailableTabs(), tab_, action == menu::Action::kTabNext ? 1 : -1);
      row_ = menu::FirstVisibleRow(refs, tab_);
      return;
    case menu::Action::kUp:
    case menu::Action::kDown:
      if (row_ >= 0) row_ = menu::MoveRow(refs, tab_, row_, action == menu::Action::kDown ? 1 : -1);
      return;
    case menu::Action::kBack:
      CloseOnUiThread();
      return;
    case menu::Action::kRestore: {
      // Changes are saved as they are made, so the defaults are saved the same way.
      const settings::RestoreReport report = settings::RestoreDefaults();
      if (report.changed) {
        if (!SaveMenuSettings(host_.save_path)) {
          REXLOG_WARN("DS2_SETTINGS_MENU could not save {}", host_.save_path.string());
        }
        if (report.audio) settings::ApplyAudioGain();
        if (report.restart) restart_pending_ = true;
        SyncCursor();
      }
      REXLOG_INFO("DS2_SETTINGS_MENU restored defaults (changed={})", report.changed);
      return;
    }
    case menu::Action::kLeft:
    case menu::Action::kRight:
    case menu::Action::kConfirm:
      break;
    case menu::Action::kToggle:
      return;
  }
  if (row_ < 0) return;
  const Row& row = settings::Rows()[row_];
  if (row.kind == Kind::kAction) {
    if (host_.toggle_debug_overlay) host_.toggle_debug_overlay();
    return;
  }
  const int dir = action == menu::Action::kLeft ? -1 : 1;
  const std::string current = CurrentValue(row);
  const std::string next = settings::StepValue(row, current, dir);
  if (next == current) return;
  if (!rex::cvar::SetFlagByName(row.cvar, next)) {
    REXLOG_WARN("DS2_SETTINGS_MENU rejected {} = {}", row.cvar, next);
    return;
  }
  if (!SaveMenuSettings(host_.save_path)) {
    REXLOG_WARN("DS2_SETTINGS_MENU could not save {}", host_.save_path.string());
  }
  if (row.restart) restart_pending_ = true;
  REXLOG_INFO("DS2_SETTINGS_MENU {} = {} (restart={})", row.cvar, next, row.restart);
}

namespace {

// Replaces the first "{}" in `text` with `value`, for the summary sentence.
void FillFirst(std::string& text, const std::string& value) {
  const size_t at = text.find("{}");
  if (at != std::string::npos) text.replace(at, 2, value);
}

// The Achievements tab: a fixed header (section name, unlock count and gamerscore), then the
// scrollable list of the game's achievements, one band each, and a last band for RetroAchievements,
// which has no official set for this title. Locked entries show the title's unachieved text.
void DrawAchievements(ImDrawList* dl, ImFont* font, float body, float small, float s,
                      const std::string& lang, const theme::MenuLayout& layout, ImVec2 panel_min,
                      ImVec2 panel_max, float pad, const std::vector<achievements::Line>& lines,
                      int cursor, const std::function<rex::ui::ImmediateTexture*(size_t)>& icon) {
  const float x0 = panel_min.x + pad + 20.0f * s, x1 = panel_max.x - pad;
  const float top = layout.body_min.y + 12.0f * s;

  // Fixed header.
  Text(dl, font, body, ImVec2(x0, top), theme::kText, settings::Text("ach_game_section", lang));
  const achievements::Summary summary = achievements::Summarize(lines);
  std::string count(settings::Text("ach_summary", lang));
  FillFirst(count, std::to_string(summary.unlocked));
  FillFirst(count, std::to_string(summary.total));
  const std::string points = std::to_string(summary.gamerscore_earned) + " pts";
  const ImVec2 count_size = TextSize(font, small, count);
  Text(dl, font, small, ImVec2(x1 - 16.0f * s - count_size.x, top), theme::kTextDim, count);
  const ImVec2 points_size = TextSize(font, small, points);
  Text(dl, font, small, ImVec2(x1 - 16.0f * s - points_size.x, top + body + 2.0f * s),
       theme::kTextDim, points);

  // Scrollable list. It scrolls just enough to keep the focused band fully visible.
  const float band_h = 62.0f * s, step = 66.0f * s;
  // The list starts below the header's second line (the gamerscore), with a small gap.
  const float list_top = top + body + 2.0f * s + small + 10.0f * s;
  const float list_bottom = layout.body_max.y - 12.0f * s;
  const float list_h = list_bottom - list_top;
  const int count_lines = static_cast<int>(lines.size());
  float scroll = 0.0f;
  if (cursor >= 0 && cursor < count_lines) {
    const float focus_bottom = static_cast<float>(cursor) * step + band_h;
    if (focus_bottom > list_h) scroll = focus_bottom - list_h;
  }
  dl->PushClipRect(ImVec2(layout.body_min.x, list_top), layout.body_max, true);
  if (lines.empty()) {
    Text(dl, font, body, ImVec2(x0 + 16.0f * s, list_top + 12.0f * s), theme::kTextDim,
         settings::Text("ach_empty", lang));
  }
  float y = list_top - scroll;
  for (size_t i = 0; i < lines.size(); ++i, y += step) {
    const achievements::Line& line = lines[i];
    const ImVec2 a(x0, y), b(x1, y + band_h);
    const bool focused = static_cast<int>(i) == cursor;
    theme::DrawRowBand(dl, a, b, focused, a.x + 28.0f * s, s);
    if (focused && settings::MenuHaloEnabled()) {
      theme::DrawFocusPulse(dl, a, b, s, ImGui::GetTime());
    }
    // Icon on the left (only for bands on screen, so off-screen icons are not loaded), then the name
    // and description, kept out of the right-hand column by a clip. A locked icon is faded.
    float text_x = a.x + 16.0f * s;
    const bool on_screen = b.y > list_top && a.y < list_bottom;
    rex::ui::ImmediateTexture* texture = on_screen ? icon(i) : nullptr;
    if (texture) {
      const float icon_px = 40.0f * s;
      const ImVec2 p0(text_x, a.y + (band_h - icon_px) * 0.5f);
      dl->AddImage(reinterpret_cast<ImTextureID>(texture), p0, ImVec2(p0.x + icon_px, p0.y + icon_px),
                   ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                   line.unlocked ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 110));
      text_x += icon_px + 12.0f * s;
    }
    dl->PushClipRect(ImVec2(a.x, a.y), ImVec2(b.x - 190.0f * s, b.y), true);
    Text(dl, font, body, ImVec2(text_x, a.y + 6.0f * s),
         focused ? theme::kSelected : theme::kText, line.label);
    const std::string_view desc = line.text.empty() ? settings::Text("ach_no_text", lang)
                                                    : std::string_view(line.text);
    Text(dl, font, small, ImVec2(text_x, a.y + 6.0f * s + body + 2.0f * s), theme::kTextDim, desc);
    dl->PopClipRect();
    // Right-hand column: gamerscore on top, unlock state below.
    const std::string_view state = settings::Text(line.unlocked ? "ach_unlocked" : "ach_locked", lang);
    const std::string score = std::to_string(line.gamerscore) + " pts";
    const ImVec2 score_size = TextSize(font, small, score);
    const ImVec2 state_size = TextSize(font, small, state);
    Text(dl, font, small, ImVec2(b.x - 16.0f * s - score_size.x, a.y + 8.0f * s), theme::kTextDim,
         score);
    Text(dl, font, small, ImVec2(b.x - 16.0f * s - state_size.x, b.y - 8.0f * s - state_size.y),
         line.unlocked ? theme::kSelected : theme::kTextDim, state);
  }

  // RetroAchievements: a separate source, shown as unavailable while it has no official set here.
  const ImVec2 ra_a(x0, y), ra_b(x1, y + band_h);
  theme::DrawRowBand(dl, ra_a, ra_b, false, ra_a.x + 28.0f * s, s);
  Text(dl, font, body, ImVec2(ra_a.x + 16.0f * s, ra_a.y + 6.0f * s), theme::kText,
       settings::Text("ach_ra_section", lang));
  Text(dl, font, small, ImVec2(ra_a.x + 16.0f * s, ra_a.y + 6.0f * s + body + 2.0f * s),
       theme::kTextDim, settings::Text("ach_ra_unavailable", lang));
  dl->PopClipRect();
}

}  // namespace

void SettingsMenu::Draw() {
  std::deque<menu::Action> actions;
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    actions.swap(queue_);
  }
  for (menu::Action a : actions) Apply(a);
  SyncCursor();

  const ImGuiIO& io = ImGui::GetIO();
  const std::string lang = settings::MenuLanguage();
  const bool overlay_visible = host_.debug_overlay_visible && host_.debug_overlay_visible();
  ImFont* font = host_.font ? host_.font : ImGui::GetFont();
  const float s = io.DisplaySize.y / 1080.0f;
  const float body = 30.0f * s;
  const float small = 22.0f * s;
  ImDrawList* dl = ImGui::GetForegroundDrawList();

  // Dim the game behind the panel.
  dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 0x70));

  const ImVec2 size(io.DisplaySize.x * 0.60f, io.DisplaySize.y * 0.70f);
  const ImVec2 min((io.DisplaySize.x - size.x) * 0.5f, (io.DisplaySize.y - size.y) * 0.5f);
  const ImVec2 max(min.x + size.x, min.y + size.y);
  const theme::MenuLayout layout = theme::DrawMenuFrame(dl, min, max, s);

  const float pad = 40.0f * s;
  // Title: four slashes, then the translated title as its own text element.
  const std::string_view title = settings::Text("menu_title", lang);
  const float title_px = 44.0f * s;  // Twice the previous 22 px (1080p reference).
  ImFont* title_font = host_.title_font ? host_.title_font : font;
  const ImVec2 title_size = TextSize(title_font, title_px, title);
  const float slash_h = 10.5f * s;
  const float title_mid = min.y + 16.0f * s + title_size.y * 0.5f;
  const float slashes_w = theme::DrawSlashes(dl, ImVec2(min.x + pad, title_mid - slash_h * 0.5f),
                                             slash_h, s, theme::kSlash);
  Text(dl, title_font, title_px, ImVec2(min.x + pad + slashes_w + 7.0f * s, min.y + 16.0f * s),
       theme::kTextDim, title);

  // Tab strip, with the L1/R1 shoulder hints on its ends (LB/RB switch tabs). The strip shrinks
  // as a whole when the tab names do not fit the panel (seven tabs in Portuguese at 16:9).
  const float shoulder_w = 36.0f * s;
  const float tab_h = 44.0f * s;
  const float tab_y = layout.header_max.y - tab_h;  // Tabs sit on the base of the header.
  float tab_x = min.x + pad + shoulder_w;
  const auto available = AvailableTabs();
  float strip_width = 0.0f;
  for (int t = 0; t < settings::kTabCount; ++t) {
    if (!available[t]) continue;
    const std::string_view name = settings::Text(settings::TabId(static_cast<settings::Tab>(t)), lang);
    strip_width += TextSize(font, body, name).x + (36.0f + 12.0f) * s;
  }
  const float strip_room = (max.x - pad - shoulder_w) - tab_x;
  const float fit = strip_width > strip_room && strip_width > 0.0f ? strip_room / strip_width : 1.0f;
  const float tab_text = body * fit;
  const ImVec2 l1 = TextSize(font, small, "L1");
  Text(dl, font, small, ImVec2(min.x + pad, tab_y + (tab_h - l1.y) * 0.5f), theme::kTextDim, "L1");
  for (int t = 0; t < settings::kTabCount; ++t) {
    if (!available[t]) continue;
    const std::string_view name = settings::Text(settings::TabId(static_cast<settings::Tab>(t)), lang);
    const ImVec2 ts = TextSize(font, tab_text, name);
    const ImVec2 a(tab_x, tab_y), b(tab_x + ts.x + 36.0f * s * fit, tab_y + tab_h);
    theme::DrawTab(dl, a, b, t == tab_, s);
    Text(dl, font, tab_text, ImVec2(a.x + 18.0f * s * fit, a.y + (tab_h - ts.y) * 0.5f),
         t == tab_ ? theme::kSelected : theme::kTextDim, name);
    tab_x = b.x + 12.0f * s * fit;
  }
  const ImVec2 r1 = TextSize(font, small, "R1");
  Text(dl, font, small, ImVec2(max.x - pad - r1.x, tab_y + (tab_h - r1.y) * 0.5f), theme::kTextDim,
       "R1");

  // Rows. The body piece clips them, so a row never draws over the header or the footer.
  const auto refs = VisibleRows();
  // Bands are 46 px tall with 5 px between them (1080p reference). When the list is taller than
  // the body, it scrolls just enough to keep the focused band fully visible.
  const float band_h = 46.0f * s;
  const float row_step = 51.0f * s;
  const float list_pad = 12.0f * s;
  const float list_h = (layout.body_max.y - layout.body_min.y) - 2.0f * list_pad;
  int shown = 0, focus_shown = -1;
  for (size_t i = 0; i < refs.size(); ++i) {
    if (refs[i].tab != tab_ || !refs[i].visible) continue;
    if (static_cast<int>(i) == row_) focus_shown = shown;
    ++shown;
  }
  float scroll = 0.0f;
  if (focus_shown >= 0) {
    const float focus_bottom = static_cast<float>(focus_shown) * row_step + band_h;
    if (focus_bottom > list_h) scroll = focus_bottom - list_h;
  }
  float y = layout.body_min.y + list_pad - scroll;
  if (settings::MenuInterferenceEnabled()) {
    theme::DrawInterference(dl, layout.body_min, layout.body_max, s, ImGui::GetTime());
  }
  dl->PushClipRect(layout.body_min, layout.body_max, true);
  const auto rows = settings::Rows();
  if (tab_ == static_cast<int>(settings::Tab::kAchievements)) {
    DrawAchievements(dl, font, body, small, s, lang, layout, min, max, pad, ach_lines_, ach_cursor_,
                     [this](size_t index) { return AchievementIcon(index); });
  }
  for (size_t i = 0; i < rows.size(); ++i) {
    if (refs[i].tab != tab_ || !refs[i].visible) continue;
    const Row& row = rows[i];
    const bool selected = static_cast<int>(i) == row_;
    const ImVec2 a(min.x + pad + 20.0f * s, y), b(max.x - pad, y + band_h);
    const std::string value = DisplayValue(row, lang, overlay_visible);
    const ImVec2 vs = TextSize(font, body, value);
    const float vx = b.x - 24.0f * s - vs.x;
    // The band's open notch sits at its bottom-left, the same place for every row.
    theme::DrawRowBand(dl, a, b, selected, a.x + 28.0f * s, s);
    if (selected && settings::MenuHaloEnabled()) {
      theme::DrawFocusPulse(dl, a, b, s, ImGui::GetTime());
    }
    const ImU32 color = selected ? theme::kSelected : theme::kText;
    const std::string_view label = settings::Text(row.label_id, lang);
    const ImVec2 ls = TextSize(font, body, label);
    const float text_y = a.y + (b.y - a.y - ls.y) * 0.5f;
    Text(dl, font, body, ImVec2(a.x + 16.0f * s, text_y), color, label);

    if (selected && row.kind != Kind::kAction) {
      // Arrows around the value hint that left/right change it.
      const float ay = a.y + (b.y - a.y) * 0.5f, ah = 8.0f * s;
      dl->AddTriangleFilled(ImVec2(vx - 22.0f * s, ay), ImVec2(vx - 12.0f * s, ay - ah),
                            ImVec2(vx - 12.0f * s, ay + ah), theme::kSelected);
      dl->AddTriangleFilled(ImVec2(b.x - 6.0f * s, ay), ImVec2(b.x - 16.0f * s, ay - ah),
                            ImVec2(b.x - 16.0f * s, ay + ah), theme::kSelected);
    }
    Text(dl, font, body, ImVec2(vx, text_y), color, value);
    if (row.restart) {
      const std::string_view tag = settings::Text("after_restart", lang);
      const ImVec2 tg = TextSize(font, small, tag);
      Text(dl, font, small, ImVec2(vx - 44.0f * s - tg.x, a.y + (b.y - a.y - tg.y) * 0.5f),
           theme::kTag, tag);
    }
    y += row_step;
  }
  dl->PopClipRect();

  // Footer piece with the button prompts. "Voltar" is not shown: B still closes the popup.
  const float gr = 12.0f * s;
  const float cy = (layout.footer_min.y + layout.footer_max.y) * 0.5f;
  float fx = min.x + pad + gr;
  theme::DrawCrossGlyph(dl, ImVec2(fx, cy), gr, theme::kText);
  std::string_view t = settings::Text("footer_select", lang);
  ImVec2 fs = TextSize(font, small, t);
  Text(dl, font, small, ImVec2(fx + gr + 10.0f * s, cy - fs.y * 0.5f), theme::kText, t);
  // Restore defaults, on the right: the triangle button (the XInput Y that the input map binds to
  // restore), then its label. The tab hint is not repeated here: L1/R1 sit on the tab strip.
  const std::string_view restore = settings::Text("footer_restore", lang);
  const ImVec2 rs = TextSize(font, small, restore);
  const float rx = max.x - pad - rs.x;
  Text(dl, font, small, ImVec2(rx, cy - rs.y * 0.5f), theme::kText, restore);
  theme::DrawTriangleGlyph(dl, ImVec2(rx - 10.0f * s - gr, cy), gr, theme::kText);
}

}  // namespace ds2
