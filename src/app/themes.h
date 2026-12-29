#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace starctx {

struct ThemePalette {
    std::string id;
    std::string name;
    bool is_dark = true;

    COLORREF bg_window;
    COLORREF bg_surface;
    COLORREF bg_panel;
    COLORREF bg_hover;
    COLORREF bg_strip;
    COLORREF bg_search;
    COLORREF border;
    COLORREF separator;
    COLORREF accent;
    COLORREF accent_soft;
    COLORREF text_primary;
    COLORREF text_secondary;
    COLORREF text_disabled;
    COLORREF badge_warn_bg;
    COLORREF badge_warn_fg;
    COLORREF badge_ok_bg;
    COLORREF badge_ok_fg;
    COLORREF shift_banner_bg;
    COLORREF shift_banner_fg;
};

const std::vector<ThemePalette>& all_themes();
const ThemePalette& resolve_theme(const std::string& id);
bool system_prefers_dark_mode();

// Dynamically applies Win10/11 DWM dark titlebar & rounded corners via LoadLibraryW("dwmapi.dll")
// (safe no-op on Windows XP SP3 / Wine with zero static dwmapi.dll import!)
void apply_dwm_styling(HWND hwnd, const ThemePalette& theme, bool rounded_popup);

// Runtime Windows XP / Server 2003 font & architecture helpers (XP lacks Segoe UI & Consolas by default)
bool is_windows_xp_or_older();
const wchar_t* ui_font_face();
const wchar_t* mono_font_face();
const char* build_arch_label();

} // namespace starctx
