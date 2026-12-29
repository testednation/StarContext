#include "themes.h"
#include "../common/menu_model.h"

namespace starctx {

const std::vector<ThemePalette>& all_themes() {
    static const std::vector<ThemePalette> kThemes = {
        {
            "win11-mica-dark", "Win11 Mica Dark", true,
            RGB(24, 26, 32),    // bg_window
            RGB(32, 35, 43),    // bg_surface
            RGB(38, 42, 52),    // bg_panel
            RGB(52, 62, 82),    // bg_hover
            RGB(28, 31, 38),    // bg_strip
            RGB(20, 22, 28),    // bg_search
            RGB(62, 68, 84),    // border
            RGB(52, 56, 68),    // separator
            RGB(96, 165, 250),  // accent (sky blue)
            RGB(36, 56, 86),    // accent_soft
            RGB(241, 245, 249), // text_primary
            RGB(148, 163, 184), // text_secondary
            RGB(94, 104, 122),  // text_disabled
            RGB(82, 52, 18),    // badge_warn_bg
            RGB(251, 191, 36),  // badge_warn_fg
            RGB(16, 64, 48),    // badge_ok_bg
            RGB(52, 211, 153),  // badge_ok_fg
            RGB(49, 46, 129),   // shift_banner_bg
            RGB(199, 210, 254), // shift_banner_fg
        },
        {
            "win11-mica-light", "Win11 Mica Light", false,
            RGB(243, 245, 249), // bg_window
            RGB(252, 253, 255), // bg_surface
            RGB(238, 242, 248), // bg_panel
            RGB(219, 234, 254), // bg_hover
            RGB(245, 247, 251), // bg_strip
            RGB(255, 255, 255), // bg_search
            RGB(203, 213, 225), // border
            RGB(226, 232, 240), // separator
            RGB(37, 99, 235),   // accent
            RGB(219, 234, 254), // accent_soft
            RGB(15, 23, 42),    // text_primary
            RGB(71, 85, 105),   // text_secondary
            RGB(148, 163, 184), // text_disabled
            RGB(254, 243, 199), // badge_warn_bg
            RGB(180, 83, 9),    // badge_warn_fg
            RGB(209, 250, 229), // badge_ok_bg
            RGB(4, 120, 87),    // badge_ok_fg
            RGB(224, 231, 255), // shift_banner_bg
            RGB(55, 48, 163),   // shift_banner_fg
        },
        {
            "starcontext-obsidian", "StarContext Obsidian", true,
            RGB(15, 17, 23),    // bg_window
            RGB(21, 24, 33),    // bg_surface
            RGB(28, 32, 44),    // bg_panel
            RGB(40, 50, 74),    // bg_hover
            RGB(18, 21, 29),    // bg_strip
            RGB(13, 15, 21),    // bg_search
            RGB(50, 58, 78),    // border
            RGB(40, 45, 60),    // separator
            RGB(56, 189, 248),  // accent (cyan)
            RGB(22, 54, 76),    // accent_soft
            RGB(248, 250, 252), // text_primary
            RGB(148, 163, 184), // text_secondary
            RGB(82, 92, 112),   // text_disabled
            RGB(88, 44, 14),    // badge_warn_bg
            RGB(253, 186, 116), // badge_warn_fg
            RGB(14, 62, 52),    // badge_ok_bg
            RGB(45, 212, 191),  // badge_ok_fg
            RGB(30, 58, 138),   // shift_banner_bg
            RGB(186, 230, 253), // shift_banner_fg
        },
        {
            "nord-frost", "Nord Frost", true,
            RGB(46, 52, 64),
            RGB(59, 66, 82),
            RGB(67, 76, 94),
            RGB(76, 86, 106),
            RGB(52, 59, 73),
            RGB(42, 48, 59),
            RGB(76, 86, 106),
            RGB(67, 76, 94),
            RGB(136, 192, 208),
            RGB(58, 78, 92),
            RGB(236, 239, 244),
            RGB(216, 222, 233),
            RGB(129, 138, 155),
            RGB(92, 70, 44),
            RGB(235, 203, 139),
            RGB(56, 84, 66),
            RGB(163, 190, 140),
            RGB(67, 76, 108),
            RGB(229, 233, 240),
        },
        {
            "classic-compact", "Classic Compact", false,
            RGB(236, 233, 216),
            RGB(248, 248, 248),
            RGB(240, 240, 240),
            RGB(49, 106, 197),
            RGB(234, 236, 240),
            RGB(255, 255, 255),
            RGB(154, 154, 154),
            RGB(208, 208, 208),
            RGB(49, 106, 197),
            RGB(214, 228, 248),
            RGB(20, 20, 20),
            RGB(84, 84, 84),
            RGB(150, 150, 150),
            RGB(255, 240, 190),
            RGB(150, 75, 0),
            RGB(215, 245, 220),
            RGB(15, 110, 45),
            RGB(220, 232, 250),
            RGB(25, 65, 140),
        },
        {
            "high-contrast", "High Contrast AAA", true,
            RGB(0, 0, 0),
            RGB(10, 10, 10),
            RGB(18, 18, 18),
            RGB(0, 90, 180),
            RGB(8, 8, 8),
            RGB(0, 0, 0),
            RGB(255, 255, 0),
            RGB(180, 180, 180),
            RGB(0, 255, 255),
            RGB(0, 70, 90),
            RGB(255, 255, 255),
            RGB(230, 230, 230),
            RGB(140, 140, 140),
            RGB(140, 70, 0),
            RGB(255, 255, 0),
            RGB(0, 90, 0),
            RGB(0, 255, 128),
            RGB(0, 0, 160),
            RGB(255, 255, 255),
        },
    };
    return kThemes;
}

bool system_prefers_dark_mode() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return true;
    }
    DWORD val = 0;
    DWORD sz = sizeof(val);
    bool dark = true;
    if (RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, nullptr, reinterpret_cast<LPBYTE>(&val), &sz) == ERROR_SUCCESS) {
        dark = (val == 0);
    }
    RegCloseKey(hKey);
    return dark;
}

const ThemePalette& resolve_theme(const std::string& id) {
    std::string target = to_lower_ascii(id);
    if (target == "auto" || target.empty()) {
        target = system_prefers_dark_mode() ? "win11-mica-dark" : "win11-mica-light";
    }
    const auto& list = all_themes();
    for (const auto& t : list) {
        if (t.id == target) return t;
    }
    return list.front();
}

void apply_dwm_styling(HWND hwnd, const ThemePalette& theme, bool rounded_popup) {
    if (!hwnd) return;
    HMODULE hDwm = LoadLibraryW(L"dwmapi.dll");
    if (!hDwm) return;
    using DwmSetWindowAttribute_t = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    auto fn = reinterpret_cast<DwmSetWindowAttribute_t>(GetProcAddress(hDwm, "DwmSetWindowAttribute"));
    if (fn) {
        BOOL dark = theme.is_dark ? TRUE : FALSE;
        fn(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
        if (rounded_popup) {
            DWORD pref = 2 /* DWMWCP_ROUND */;
            fn(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &pref, sizeof(pref));
        }
    }
    FreeLibrary(hDwm);
}

bool is_windows_xp_or_older() {
#ifdef STARCONTEXT_XP
    OSVERSIONINFOW osv{};
    osv.dwOSVersionInfoSize = sizeof(osv);
    if (GetVersionExW(&osv)) {
        return osv.dwMajorVersion < 6;
    }
    return true;
#else
    DWORD ver = GetVersion();
    DWORD major = LOBYTE(LOWORD(ver));
    return major < 6;
#endif
}

const wchar_t* ui_font_face() {
    return is_windows_xp_or_older() ? L"Tahoma" : L"Segoe UI";
}

const wchar_t* mono_font_face() {
    return is_windows_xp_or_older() ? L"Courier New" : L"Consolas";
}

const char* build_arch_label() {
#ifdef _WIN64
    return "Win64 (x64) + WoW64 32-bit";
#elif defined(STARCONTEXT_XP)
    return "Win32 XP SP3 (5.01)";
#else
    return "Win32 (x86)";
#endif
}

} // namespace starctx
