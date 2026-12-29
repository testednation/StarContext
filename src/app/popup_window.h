#pragma once
#include "../common/config.h"
#include "../common/menu_model.h"
#include "themes.h"
#include <windows.h>
#include <string>

namespace starctx {

struct PopupRenderState {
    int hover_index = -1;       // Hover index in filtered list
    int hover_pin = -1;         // Hover index in quick-action icon strip
    bool shift_held = false;
    std::string filter_query;
    bool strip_at_bottom = false;
    bool auto_copied_badge = false; // Shows subtle "PATH COPIED" pill when auto-copy on highlight triggers
};

struct PopupMetrics {
    int width = 344;
    int height = 420;
    int header_h = 44;
    int strip_h = 44;
    int search_h = 34;
    int shift_h = 24;
    int row_h = 30;
    int sep_h = 10;
    int pad = 8;
};

struct PopupSelectionResult {
    bool accepted = false;
    bool is_pinned = false;
    bool shift_held = false;
    MenuItem chosen_item;
};

PopupMetrics measure_popup_surface(const MenuModel& model, const Config& cfg, const PopupRenderState& state);

// Shared vector-drawn high-DPI surface renderer used by:
// 1. Live StarContext floating popup window
// 2. StarContext Studio live designer preview
// 3. Automated screenshot showcase renderer
void draw_popup_surface(HDC hdc, const RECT& bounds, const MenuModel& model,
                        const Config& cfg, const ThemePalette& theme, const PopupRenderState& state);

// Displays an interactive topmost StarContext popup at (screen_x, screen_y) and runs its modal loop.
PopupSelectionResult show_interactive_popup(HWND owner, const MenuModel& model,
                                            const Config& cfg, int screen_x, int screen_y);

} // namespace starctx
