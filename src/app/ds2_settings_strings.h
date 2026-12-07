#pragma once
// Menu text in Portuguese and English, looked up by label id. Text() falls back to English, then
// to the id itself. Unit-tested by tests/cpp/ds2_settings_rows_test.cpp (every id has both).

#include <string_view>

namespace ds2::settings {

struct StringEntry {
  std::string_view id;
  std::string_view pt;
  std::string_view en;
};

inline constexpr StringEntry kStrings[] = {
    // Tabs
    {"tab_graphics", "Gráficos", "Graphics"},
    {"tab_audio", "Áudio", "Audio"},
    {"tab_gameplay", "Jogo", "Gameplay"},
    {"tab_debug", "Depuração", "Debug"},
    // Rows
    {"row_resolution", "Resolução de saída", "Output resolution"},
    {"row_render_scale", "Escala de renderização", "Render scale"},
    {"row_upscaler", "Upscaler", "Upscaler"},
    {"row_sharpness_fsr", "Redução de nitidez (FSR)", "Sharpness reduction (FSR)"},
    {"row_sharpness_cas", "Nitidez extra (CAS)", "Extra sharpness (CAS)"},
    {"row_vsync", "VSync", "VSync"},
    {"row_volume", "Volume", "Volume"},
    {"row_mute", "Mudo", "Mute"},
    {"row_game_language", "Idioma do jogo", "Game language"},
    {"row_menu_language", "Idioma do menu", "Menu language"},
    {"row_perf_overlay", "Overlay de desempenho", "Performance overlay"},
    {"row_log_level", "Nível de log", "Log level"},
    // Choices
    {"up_bilinear", "Bilinear", "Bilinear"},
    {"up_cas", "AMD CAS", "AMD CAS"},
    {"up_fsr", "AMD FSR", "AMD FSR"},
    {"lang_en", "English", "English"},
    {"lang_fr", "Français", "Français"},
    {"lang_es", "Español", "Español"},
    {"menu_pt", "Português", "Português"},
    {"menu_en", "English", "English"},
    {"log_info", "Info", "Info"},
    {"log_debug", "Debug", "Debug"},
    {"log_trace", "Trace", "Trace"},
    // Chrome
    {"menu_title", "Configurações", "Settings"},
    {"on", "Ligado", "On"},
    {"off", "Desligado", "Off"},
    {"after_restart", "Após reiniciar", "After restart"},
    {"footer_select", "Selecionar", "Select"},
    {"footer_back", "Voltar", "Back"},
    {"footer_tab", "L1/R1  Aba", "L1/R1  Tab"},
    {"restart_notice", "Algumas mudanças valem na próxima vez que o jogo iniciar.",
     "Some changes take effect the next time the game starts."},
    {"action_show", "Mostrar", "Show"},
    {"action_hide", "Ocultar", "Hide"},
};

// Ids used by the menu chrome (not referenced from the row table).
inline constexpr std::string_view kUiStringIds[] = {
    "tab_graphics",  "tab_audio",   "tab_gameplay", "tab_debug",      "menu_title",
    "on",            "off",         "after_restart", "footer_select", "footer_back",
    "footer_tab",    "restart_notice", "action_show", "action_hide",
};

inline std::string_view Text(std::string_view id, std::string_view lang) {
  for (const auto& e : kStrings) {
    if (e.id == id) return lang == "pt" ? e.pt : e.en;
  }
  return id;
}

}  // namespace ds2::settings
