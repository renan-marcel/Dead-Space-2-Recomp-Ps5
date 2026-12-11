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
    {"tab_achievements", "Conquistas", "Achievements"},
    {"tab_performance", "Desempenho", "Performance"},
    {"tab_textures", "Texturas", "Textures"},
    {"tab_debug", "Depuração", "Debug"},
    // Rows
    {"row_resolution", "Resolução de saída", "Output resolution"},
    {"row_render_scale", "Escala de renderização", "Render scale"},
    {"row_upscaler", "Upscaler", "Upscaler"},
    {"row_sharpness_fsr", "Redução de nitidez (FSR)", "Sharpness reduction (FSR)"},
    {"row_sharpness_cas", "Nitidez extra (CAS)", "Extra sharpness (CAS)"},
    {"row_frame_rate", "Taxa de quadros", "Frame rate"},
    {"row_vsync", "VSync", "VSync"},
    {"row_tc_soft", "Cache de texturas (leve, MB)", "Texture cache (soft, MB)"},
    {"row_tc_hard", "Cache de texturas (máximo, MB)", "Texture cache (hard, MB)"},
    {"row_frame_generation", "Geração de quadros (2x)", "Frame generation (2x)"},
    {"row_volume", "Volume", "Volume"},
    {"row_mute", "Mudo", "Mute"},
    {"row_game_language", "Idioma do jogo", "Game language"},
    {"row_menu_language", "Idioma do menu", "Menu language"},
    {"row_hud_fps", "Contador de FPS", "FPS counter"},
    {"row_hud_cpu", "Uso de CPU", "CPU usage"},
    {"row_hud_memory", "Uso de memória", "Memory usage"},
    {"row_hud_gpu", "Uso de GPU", "GPU usage"},
    {"row_hud_position", "Posição dos indicadores", "Indicator position"},
    {"row_ct_dump", "Exportar texturas", "Dump textures"},
    {"row_ct_dump_preview", "Prévia PNG dos dumps", "PNG dump previews"},
    {"row_ct_replace", "Usar pack de texturas", "Use texture pack"},
    {"row_ct_memory", "Memória para texturas", "Texture memory"},
    {"row_ct_max_size", "Tamanho máximo", "Maximum size"},
    {"row_ct_diagnostics", "Diagnóstico de texturas", "Texture diagnostics"},
    {"row_perf_overlay", "Overlay de depuração", "Debug overlay"},
    {"row_log_level", "Nível de log", "Log level"},
    // Choices
    {"up_bilinear", "Bilinear", "Bilinear"},
    {"up_cas", "AMD CAS", "AMD CAS"},
    {"up_fsr", "AMD FSR", "AMD FSR"},
    {"fps_30", "30 FPS (original)", "30 FPS (original)"},
    {"fps_60", "60 FPS (experimental)", "60 FPS (experimental)"},
    {"lang_en", "English", "English"},
    {"lang_fr", "Français", "Français"},
    {"lang_es", "Español", "Español"},
    {"menu_pt", "Português", "Português"},
    {"menu_en", "English", "English"},
    {"pos_top_right", "Superior direito", "Top right"},
    {"pos_top_left", "Superior esquerdo", "Top left"},
    {"pos_bottom_right", "Inferior direito", "Bottom right"},
    {"pos_bottom_left", "Inferior esquerdo", "Bottom left"},
    {"ct_mem_256", "256 MB", "256 MB"},
    {"ct_mem_512", "512 MB", "512 MB"},
    {"ct_mem_1024", "1024 MB", "1024 MB"},
    {"ct_mem_2048", "2048 MB", "2048 MB"},
    {"log_info", "Info", "Info"},
    {"log_debug", "Debug", "Debug"},
    {"log_trace", "Trace", "Trace"},
    // Chrome
    {"menu_title", "Config", "Config"},
    {"on", "Ligado", "On"},
    {"off", "Desligado", "Off"},
    {"after_restart", "Após reiniciar", "After restart"},
    {"footer_select", "Selecionar", "Select"},
    {"footer_back", "Voltar", "Back"},
    {"footer_tab", "L1/R1  Aba", "L1/R1  Tab"},
    {"footer_restore", "Restaurar padrões", "Restore defaults"},
    {"restart_notice", "Algumas mudanças valem na próxima vez que o jogo iniciar.",
     "Some changes take effect the next time the game starts."},
    {"action_show", "Mostrar", "Show"},
    {"action_hide", "Ocultar", "Hide"},
    {"achievements_placeholder", "Em desenvolvimento: as conquistas do jogo aparecerão aqui.",
     "In development: the game's achievements will appear here."},
    {"ach_game_section", "Conquistas do jogo", "Game achievements"},
    {"ach_ra_section", "RetroAchievements", "RetroAchievements"},
    {"ach_ra_unavailable",
     "Indisponível: o RetroAchievements não tem um conjunto oficial reconhecido para este jogo.",
     "Unavailable: RetroAchievements has no recognized official set for this game."},
    {"ach_unlocked", "Desbloqueada", "Unlocked"},
    {"ach_locked", "Bloqueada", "Locked"},
    {"ach_empty", "Este título não informou conquistas.", "This title reports no achievements."},
    {"ach_untitled", "Conquista sem nome", "Untitled achievement"},
    {"ach_no_text", "Sem descrição.", "No description."},
    {"ach_summary", "{} de {} desbloqueadas", "{} of {} unlocked"},
};

// Ids used by the menu chrome (not referenced from the row table).
inline constexpr std::string_view kUiStringIds[] = {
    "tab_graphics",  "tab_audio",   "tab_gameplay", "tab_achievements", "tab_performance", "tab_textures", "tab_debug",      "menu_title",
    "on",            "off",         "after_restart", "footer_select", "footer_back",
    "footer_tab",    "footer_restore", "restart_notice", "action_show", "action_hide", "achievements_placeholder",
    "ach_game_section", "ach_ra_section", "ach_ra_unavailable", "ach_unlocked", "ach_locked",
    "ach_empty", "ach_untitled", "ach_no_text", "ach_summary",
};

inline std::string_view Text(std::string_view id, std::string_view lang) {
  for (const auto& e : kStrings) {
    if (e.id == id) return lang == "pt" ? e.pt : e.en;
  }
  return id;
}

}  // namespace ds2::settings
