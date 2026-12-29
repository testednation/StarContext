#include "popup_window.h"
#include "shell_enum.h"
#include "builtin_actions.h"

#include <algorithm>
#include <cstdio>

namespace starctx {

static void fill_round_rect(HDC hdc, const RECT& rc, int radius, COLORREF fill, COLORREF border, bool draw_border = true) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = draw_border ? CreatePen(PS_SOLID, 1, border) : static_cast<HPEN>(GetStockObject(NULL_PEN));
    HGDIOBJ oldBr = SelectObject(hdc, br);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(br);
    if (draw_border) DeleteObject(pen);
}

static void draw_glyph_icon(HDC hdc, const std::string& glyph, int cx, int cy, COLORREF color, COLORREF accent) {
    HPEN pen = CreatePen(PS_SOLID, 2, color);
    HPEN accPen = CreatePen(PS_SOLID, 2, accent);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    HGDIOBJ oldBr = SelectObject(hdc, GetStockObject(NULL_BRUSH));

    if (glyph == "CUT") {
        Ellipse(hdc, cx - 6, cy + 1, cx - 1, cy + 6);
        Ellipse(hdc, cx + 1, cy + 1, cx + 6, cy + 6);
        MoveToEx(hdc, cx - 4, cy + 1, nullptr); LineTo(hdc, cx + 4, cy - 6);
        MoveToEx(hdc, cx + 4, cy + 1, nullptr); LineTo(hdc, cx - 4, cy - 6);
    } else if (glyph == "COPY") {
        Rectangle(hdc, cx - 5, cy - 6, cx + 2, cy + 2);
        Rectangle(hdc, cx - 2, cy - 2, cx + 6, cy + 6);
    } else if (glyph == "PST") {
        Rectangle(hdc, cx - 5, cy - 4, cx + 5, cy + 6);
        Rectangle(hdc, cx - 3, cy - 6, cx + 3, cy - 3);
    } else if (glyph == "REN") {
        MoveToEx(hdc, cx - 5, cy + 5, nullptr); LineTo(hdc, cx + 4, cy - 5);
        MoveToEx(hdc, cx - 6, cy + 6, nullptr); LineTo(hdc, cx + 6, cy + 6);
    } else if (glyph == "PATH") {
        SelectObject(hdc, accPen);
        MoveToEx(hdc, cx - 5, cy + 5, nullptr); LineTo(hdc, cx - 1, cy - 5);
        MoveToEx(hdc, cx + 1, cy + 5, nullptr); LineTo(hdc, cx + 5, cy - 5);
    } else if (glyph == "DEL") {
        MoveToEx(hdc, cx - 6, cy - 4, nullptr); LineTo(hdc, cx + 6, cy - 4);
        Rectangle(hdc, cx - 4, cy - 4, cx + 4, cy + 6);
        MoveToEx(hdc, cx - 2, cy - 6, nullptr); LineTo(hdc, cx + 2, cy - 6);
    } else if (glyph == "PROP" || glyph == "GEAR") {
        Ellipse(hdc, cx - 5, cy - 5, cx + 5, cy + 5);
        Ellipse(hdc, cx - 2, cy - 2, cx + 2, cy + 2);
    } else if (glyph == "TERM") {
        SelectObject(hdc, accPen);
        Rectangle(hdc, cx - 6, cy - 5, cx + 6, cy + 5);
        MoveToEx(hdc, cx - 4, cy - 2, nullptr); LineTo(hdc, cx - 1, cy); LineTo(hdc, cx - 4, cy + 2);
        MoveToEx(hdc, cx, cy + 2, nullptr); LineTo(hdc, cx + 4, cy + 2);
    } else if (glyph == "HASH") {
        SelectObject(hdc, accPen);
        MoveToEx(hdc, cx - 3, cy - 6, nullptr); LineTo(hdc, cx - 3, cy + 6);
        MoveToEx(hdc, cx + 3, cy - 6, nullptr); LineTo(hdc, cx + 3, cy + 6);
        MoveToEx(hdc, cx - 6, cy - 2, nullptr); LineTo(hdc, cx + 6, cy - 2);
        MoveToEx(hdc, cx - 6, cy + 2, nullptr); LineTo(hdc, cx + 6, cy + 2);
    } else if (glyph == "SHIELD") {
        SelectObject(hdc, accPen);
        POINT pts[5] = {{cx, cy - 6}, {cx + 5, cy - 3}, {cx + 4, cy + 2}, {cx, cy + 6}, {cx - 4, cy + 2}};
        Polygon(hdc, pts, 5);
    } else if (glyph == "GIT") {
        SelectObject(hdc, accPen);
        Ellipse(hdc, cx - 5, cy - 6, cx - 1, cy - 2);
        Ellipse(hdc, cx - 5, cy + 2, cx - 1, cy + 6);
        Ellipse(hdc, cx + 2, cy - 2, cx + 6, cy + 2);
        MoveToEx(hdc, cx - 3, cy - 2, nullptr); LineTo(hdc, cx - 3, cy + 2);
        MoveToEx(hdc, cx - 3, cy, nullptr); LineTo(hdc, cx + 2, cy);
    } else if (glyph == "DIR") {
        MoveToEx(hdc, cx - 6, cy - 5, nullptr); LineTo(hdc, cx - 1, cy - 5);
        LineTo(hdc, cx + 1, cy - 3); LineTo(hdc, cx + 6, cy - 3);
        LineTo(hdc, cx + 6, cy + 5); LineTo(hdc, cx - 6, cy + 5);
        LineTo(hdc, cx - 6, cy - 5);
    } else if (glyph == "OPEN") {
        SelectObject(hdc, accPen);
        Rectangle(hdc, cx - 6, cy - 5, cx + 6, cy + 5);
        MoveToEx(hdc, cx - 2, cy + 2, nullptr); LineTo(hdc, cx + 3, cy - 3);
    } else {
        // Default crisp diamond/action mark
        POINT pts[4] = {{cx, cy - 5}, {cx + 5, cy}, {cx, cy + 5}, {cx - 5, cy}};
        Polygon(hdc, pts, 4);
    }

    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);
    DeleteObject(accPen);
}

PopupMetrics measure_popup_surface(const MenuModel& model, const Config& cfg, const PopupRenderState& state) {
    PopupMetrics m;
    m.width = cfg.compact_density ? 316 : 352;
    m.row_h = cfg.compact_density ? 26 : 31;
    m.header_h = cfg.show_header_summary ? 44 : 0;
    m.strip_h = (cfg.show_icon_strip && !model.pinned_actions.empty()) ? 44 : 0;
    m.search_h = cfg.enable_type_to_filter ? 34 : 0;
    m.shift_h = (cfg.enable_shift_morph && state.shift_held) ? 24 : 0;

    auto matches = filter_menu_items(model.items, state.filter_query);
    int items_h = 0;
    int shown = 0;
    for (const auto& fm : matches) {
        if (shown >= 16) break;
        const MenuItem& it = (fm.child_index >= 0) ? model.items[fm.item_index].children[fm.child_index]
                                                   : model.items[fm.item_index];
        items_h += (it.kind == ActionKind::Separator) ? m.sep_h : m.row_h;
        ++shown;
    }
    if (matches.empty()) items_h = m.row_h + 6;

    m.height = m.pad * 2 + m.header_h + m.strip_h + m.search_h + m.shift_h + items_h + 8;
    return m;
}

void draw_popup_surface(HDC hdc, const RECT& bounds, const MenuModel& model,
                        const Config& cfg, const ThemePalette& theme, const PopupRenderState& state) {
    PopupMetrics m = measure_popup_surface(model, cfg, state);
    SetBkMode(hdc, TRANSPARENT);

    // Outer container with subtle border
    fill_round_rect(hdc, bounds, 12, theme.bg_surface, theme.border, true);

    const wchar_t* face = ui_font_face();
    HFONT fTitle = CreateFontW(-13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    HFONT fBody  = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    HFONT fBold  = CreateFontW(-13, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    HFONT fSmall = CreateFontW(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    HFONT fMini  = CreateFontW(-10, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    HGDIOBJ oldFont = SelectObject(hdc, fBody);

    int x0 = bounds.left + m.pad;
    int x1 = bounds.right - m.pad;
    int y = bounds.top + m.pad;

    // 1. Header summary + Active Local Shell badge + Auto-Copied Path pill
    if (m.header_h > 0) {
        RECT hrc = {x0, y, x1, y + m.header_h - 4};
        fill_round_rect(hdc, hrc, 8, theme.bg_panel, theme.border, false);

        int titleRight = hrc.right - 10;
        if (state.auto_copied_badge || cfg.auto_copy_on_highlight) {
            RECT cpRc = {hrc.right - 84, hrc.top + 5, hrc.right - 6, hrc.top + 21};
            fill_round_rect(hdc, cpRc, 5, theme.badge_ok_bg, theme.badge_ok_fg, false);
            SelectObject(hdc, fMini);
            SetTextColor(hdc, theme.badge_ok_fg);
            DrawTextW(hdc, L"PATH COPIED", -1, &cpRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            titleRight = cpRc.left - 6;
        }

        RECT titleRc = {hrc.left + 10, hrc.top + 4, titleRight, hrc.top + 21};
        SelectObject(hdc, fTitle);
        SetTextColor(hdc, theme.text_primary);
        std::wstring summary = utf8_to_wide(model.context.summary_header());
        DrawTextW(hdc, summary.c_str(), -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

        // Subtitle: Host local shell + unified badge
        std::string host = !model.context.host_process.empty()
                               ? model.context.host_process
                               : (!model.context.active_local_shell.empty() ? model.context.active_local_shell : "Local Shell");
        std::string sub = "Host: " + host + (model.merged_win11_unified ? "  |  Unified Menu" : "");
        if (model.context.is_git_repo) sub += "  |  Git";
        RECT subRc = {hrc.left + 10, hrc.top + 21, hrc.right - 10, hrc.bottom - 2};
        SelectObject(hdc, fSmall);
        SetTextColor(hdc, theme.accent);
        std::wstring wsub = utf8_to_wide(sub);
        DrawTextW(hdc, wsub.c_str(), -1, &subRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

        y += m.header_h;
    }

    auto draw_icon_strip = [&](int sy) {
        if (m.strip_h <= 0 || model.pinned_actions.empty()) return;
        RECT src = {x0, sy, x1, sy + m.strip_h - 6};
        fill_round_rect(hdc, src, 8, theme.bg_strip, theme.separator, true);

        int n = static_cast<int>(model.pinned_actions.size());
        int cell_w = (src.right - src.left - 8) / std::max(1, n);
        for (int i = 0; i < n; ++i) {
            const auto& pin = model.pinned_actions[i];
            RECT btn = {src.left + 4 + i * cell_w, src.top + 3, src.left + 4 + (i + 1) * cell_w - 2, src.bottom - 3};
            if (state.hover_pin == i) {
                fill_round_rect(hdc, btn, 6, theme.bg_hover, theme.accent, true);
            }
            int cx = (btn.left + btn.right) / 2;
            int cy = (btn.top + btn.bottom) / 2 - 4;
            draw_glyph_icon(hdc, pin.icon_glyph, cx, cy,
                            state.hover_pin == i ? theme.accent : theme.text_primary, theme.accent);

            RECT lblRc = {btn.left, btn.bottom - 12, btn.right, btn.bottom};
            SelectObject(hdc, fMini);
            SetTextColor(hdc, state.hover_pin == i ? theme.text_primary : theme.text_secondary);
            std::string shortLbl = (state.shift_held && !pin.shift_label.empty()) ? pin.shift_label : pin.label;
            // Keep strip micro-label compact
            size_t sp = shortLbl.find(' ');
            if (sp != std::string::npos && shortLbl.size() > 7) shortLbl = shortLbl.substr(0, sp);
            std::wstring wlbl = utf8_to_wide(shortLbl);
            DrawTextW(hdc, wlbl.c_str(), -1, &lblRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        }
    };

    if (!state.strip_at_bottom && m.strip_h > 0) {
        draw_icon_strip(y);
        y += m.strip_h;
    }

    // 2. Type-to-filter search box
    if (m.search_h > 0) {
        RECT sbox = {x0, y, x1, y + m.search_h - 6};
        fill_round_rect(hdc, sbox, 7, theme.bg_search,
                        state.filter_query.empty() ? theme.border : theme.accent, true);

        // Magnifying glass vector icon
        int mx = sbox.left + 14;
        int my = (sbox.top + sbox.bottom) / 2;
        HPEN spen = CreatePen(PS_SOLID, 2, state.filter_query.empty() ? theme.text_secondary : theme.accent);
        HGDIOBJ op = SelectObject(hdc, spen);
        HGDIOBJ ob = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Ellipse(hdc, mx - 5, my - 5, mx + 3, my + 3);
        MoveToEx(hdc, mx + 2, my + 2, nullptr);
        LineTo(hdc, mx + 6, my + 6);
        SelectObject(hdc, op);
        SelectObject(hdc, ob);
        DeleteObject(spen);

        RECT textRc = {sbox.left + 26, sbox.top, sbox.right - 8, sbox.bottom};
        SelectObject(hdc, fSmall);
        if (state.filter_query.empty()) {
            SetTextColor(hdc, theme.text_secondary);
            DrawTextW(hdc, L"Type to filter commands...  (Hold Shift to morph)", -1, &textRc,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        } else {
            SetTextColor(hdc, theme.text_primary);
            std::wstring q = utf8_to_wide(state.filter_query + "|");
            DrawTextW(hdc, q.c_str(), -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        }
        y += m.search_h;
    }

    // 3. Shift-Morph Active Banner
    if (m.shift_h > 0) {
        RECT shrc = {x0, y, x1, y + m.shift_h - 4};
        fill_round_rect(hdc, shrc, 6, theme.shift_banner_bg, theme.accent, false);
        SelectObject(hdc, fMini);
        SetTextColor(hdc, theme.shift_banner_fg);
        DrawTextW(hdc, L"SHIFT ACTIVE  -  Showing elevated / alternate verbs in-place", -1, &shrc,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        y += m.shift_h;
    }

    // 4. Unified Menu Items
    auto matches = filter_menu_items(model.items, state.filter_query);
    int drawn = 0;
    for (int idx = 0; idx < static_cast<int>(matches.size()) && drawn < 16; ++idx) {
        const auto& fm = matches[idx];
        const MenuItem& it = (fm.child_index >= 0) ? model.items[fm.item_index].children[fm.child_index]
                                                   : model.items[fm.item_index];
        if (it.kind == ActionKind::Separator) {
            int sy = y + m.sep_h / 2;
            HPEN lpen = CreatePen(PS_SOLID, 1, theme.separator);
            HGDIOBJ op = SelectObject(hdc, lpen);
            MoveToEx(hdc, x0 + 8, sy, nullptr);
            LineTo(hdc, x1 - 8, sy);
            SelectObject(hdc, op);
            DeleteObject(lpen);
            y += m.sep_h;
            ++drawn;
            continue;
        }

        RECT rrc = {x0, y + 1, x1, y + m.row_h - 1};
        bool hovered = (state.hover_index == idx);
        if (hovered && it.enabled) {
            fill_round_rect(hdc, rrc, 6, theme.bg_hover, theme.accent, false);
            // Crisp accent left indicator bar
            RECT bar = {rrc.left + 2, rrc.top + 5, rrc.left + 5, rrc.bottom - 5};
            fill_round_rect(hdc, bar, 2, theme.accent, theme.accent, false);
        }

        // Vector icon
        draw_glyph_icon(hdc, it.icon_glyph, rrc.left + 19, (rrc.top + rrc.bottom) / 2,
                        it.enabled ? (hovered ? theme.accent : theme.text_primary) : theme.text_disabled,
                        theme.accent);

        // Label (morphed in-place if Shift held!)
        bool morphed = (cfg.enable_shift_morph && state.shift_held && !it.shift_label.empty());
        std::string disp = morphed ? it.shift_label : it.label;
        if (fm.child_index >= 0) {
            disp = model.items[fm.item_index].label + " > " + disp;
        }

        int right_edge = rrc.right - 10;

        // Submenu chevron
        if (it.kind == ActionKind::Submenu) {
            RECT chevRc = {right_edge - 14, rrc.top, right_edge, rrc.bottom};
            SelectObject(hdc, fBold);
            SetTextColor(hdc, theme.text_secondary);
            DrawTextW(hdc, L">", -1, &chevRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            right_edge -= 18;
        }

        // Latency badge on slow extensions (or submenu child count)
        if (cfg.show_latency_badges && it.latency_ms > cfg.extension_timeout_ms) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%ums", it.latency_ms);
            RECT brc = {right_edge - 44, rrc.top + 5, right_edge, rrc.bottom - 5};
            fill_round_rect(hdc, brc, 6, theme.badge_warn_bg, theme.badge_warn_fg, false);
            SelectObject(hdc, fMini);
            SetTextColor(hdc, theme.badge_warn_fg);
            std::wstring wb = utf8_to_wide(buf);
            DrawTextW(hdc, wb.c_str(), -1, &brc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            right_edge -= 50;
        } else if (it.kind == ActionKind::Submenu && !it.children.empty()) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%zu", it.children.size());
            RECT brc = {right_edge - 24, rrc.top + 6, right_edge, rrc.bottom - 6};
            fill_round_rect(hdc, brc, 6, theme.accent_soft, theme.accent, false);
            SelectObject(hdc, fMini);
            SetTextColor(hdc, theme.accent);
            std::wstring wb = utf8_to_wide(buf);
            DrawTextW(hdc, wb.c_str(), -1, &brc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            right_edge -= 30;
        } else if (!it.shortcut.empty()) {
            RECT scRc = {right_edge - 76, rrc.top, right_edge, rrc.bottom};
            SelectObject(hdc, fSmall);
            SetTextColor(hdc, theme.text_secondary);
            std::wstring wsc = utf8_to_wide(it.shortcut);
            DrawTextW(hdc, wsc.c_str(), -1, &scRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            right_edge -= 80;
        }

        RECT lblRc = {rrc.left + 36, rrc.top, right_edge, rrc.bottom};
        SelectObject(hdc, it.is_default ? fBold : fBody);
        SetTextColor(hdc, !it.enabled ? theme.text_disabled : (morphed ? theme.accent : theme.text_primary));
        std::wstring wdisp = utf8_to_wide(disp);
        DrawTextW(hdc, wdisp.c_str(), -1, &lblRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

        y += m.row_h;
        ++drawn;
    }

    if (matches.empty()) {
        RECT emptyRc = {x0 + 10, y + 4, x1 - 10, y + m.row_h};
        SelectObject(hdc, fSmall);
        SetTextColor(hdc, theme.text_secondary);
        DrawTextW(hdc, L"No matching commands. Press Backspace or Esc.", -1, &emptyRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    if (state.strip_at_bottom && m.strip_h > 0) {
        draw_icon_strip(bounds.bottom - m.pad - m.strip_h + 4);
    }

    SelectObject(hdc, oldFont);
    DeleteObject(fTitle);
    DeleteObject(fBody);
    DeleteObject(fBold);
    DeleteObject(fSmall);
    DeleteObject(fMini);
}

namespace {

struct InteractivePopupCtx {
    const MenuModel* model = nullptr;
    const Config* cfg = nullptr;
    const ThemePalette* theme = nullptr;
    PopupRenderState state;
    PopupSelectionResult result;
    bool done = false;
};

int hit_test_row(const InteractivePopupCtx& ctx, int px, int py, int client_w) {
    PopupMetrics m = measure_popup_surface(*ctx.model, *ctx.cfg, ctx.state);
    int y = m.pad + m.header_h + (ctx.state.strip_at_bottom ? 0 : m.strip_h) + m.search_h + m.shift_h;
    if (px < m.pad || px > client_w - m.pad) return -1;

    auto matches = filter_menu_items(ctx.model->items, ctx.state.filter_query);
    for (int i = 0; i < static_cast<int>(matches.size()) && i < 16; ++i) {
        const auto& fm = matches[i];
        const MenuItem& it = (fm.child_index >= 0) ? ctx.model->items[fm.item_index].children[fm.child_index]
                                                   : ctx.model->items[fm.item_index];
        int h = (it.kind == ActionKind::Separator) ? m.sep_h : m.row_h;
        if (py >= y && py < y + h) {
            return (it.kind == ActionKind::Separator) ? -1 : i;
        }
        y += h;
    }
    return -1;
}

int hit_test_pin(const InteractivePopupCtx& ctx, int px, int py, int client_w, int client_h) {
    PopupMetrics m = measure_popup_surface(*ctx.model, *ctx.cfg, ctx.state);
    if (m.strip_h <= 0 || ctx.model->pinned_actions.empty()) return -1;
    int sy = ctx.state.strip_at_bottom ? (client_h - m.pad - m.strip_h + 4) : (m.pad + m.header_h);
    if (py < sy || py > sy + m.strip_h - 6) return -1;
    int x0 = m.pad + 4;
    int x1 = client_w - m.pad - 4;
    if (px < x0 || px >= x1) return -1;
    int n = static_cast<int>(ctx.model->pinned_actions.size());
    int cell_w = std::max(1, (x1 - x0) / n);
    int idx = (px - x0) / cell_w;
    return (idx >= 0 && idx < n) ? idx : -1;
}

LRESULT CALLBACK PopupWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* ctx = reinterpret_cast<InteractivePopupCtx*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return TRUE;
    }
    if (!ctx) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        draw_popup_surface(mem, rc, *ctx->model, *ctx->cfg, *ctx->theme, ctx->state);
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        RECT rc; GetClientRect(hwnd, &rc);
        int x = static_cast<int>(static_cast<short>(LOWORD(lParam)));
        int y = static_cast<int>(static_cast<short>(HIWORD(lParam)));
        int nr = hit_test_row(*ctx, x, y, rc.right);
        int np = hit_test_pin(*ctx, x, y, rc.right, rc.bottom);
        if (nr != ctx->state.hover_index || np != ctx->state.hover_pin) {
            ctx->state.hover_index = nr;
            ctx->state.hover_pin = np;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        RECT rc; GetClientRect(hwnd, &rc);
        int x = static_cast<int>(static_cast<short>(LOWORD(lParam)));
        int y = static_cast<int>(static_cast<short>(HIWORD(lParam)));

        // UX Tweak: Click selection header to copy full path (Shift+Click: filename only)
        PopupMetrics m = measure_popup_surface(*ctx->model, *ctx->cfg, ctx->state);
        if (ctx->cfg->click_header_copies_path && m.header_h > 0 &&
            y >= m.pad && y < m.pad + m.header_h - 4 && x >= m.pad && x <= rc.right - m.pad) {
            AutoCopyFormat fmt = ctx->state.shift_held ? AutoCopyFormat::FilenameOnly : ctx->cfg->auto_copy_format;
            std::string txt = format_auto_copy_paths(ctx->model->context, fmt);
            if (!txt.empty() && copy_utf8_to_clipboard(hwnd, txt)) {
                ctx->state.auto_copied_badge = true;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        int np = hit_test_pin(*ctx, x, y, rc.right, rc.bottom);
        if (np >= 0) {
            ctx->result.accepted = true;
            ctx->result.is_pinned = true;
            ctx->result.shift_held = ctx->state.shift_held;
            ctx->result.chosen_item = ctx->model->pinned_actions[np];
            ctx->done = true;
            return 0;
        }
        int nr = hit_test_row(*ctx, x, y, rc.right);
        auto matches = filter_menu_items(ctx->model->items, ctx->state.filter_query);
        if (nr >= 0 && nr < static_cast<int>(matches.size())) {
            const auto& fm = matches[nr];
            const MenuItem& it = (fm.child_index >= 0) ? ctx->model->items[fm.item_index].children[fm.child_index]
                                                       : ctx->model->items[fm.item_index];
            if (it.enabled) {
                ctx->result.accepted = true;
                ctx->result.shift_held = ctx->state.shift_held;
                ctx->result.chosen_item = it;
                ctx->done = true;
            }
        }
        return 0;
    }
    case WM_MBUTTONDOWN: {
        // UX Tweak: Middle-click runs the Shift-morphed / elevated alternate verb directly!
        if (!ctx->cfg->middle_click_runs_shift_verb) return 0;
        RECT rc; GetClientRect(hwnd, &rc);
        int x = static_cast<int>(static_cast<short>(LOWORD(lParam)));
        int y = static_cast<int>(static_cast<short>(HIWORD(lParam)));
        int nr = hit_test_row(*ctx, x, y, rc.right);
        auto matches = filter_menu_items(ctx->model->items, ctx->state.filter_query);
        if (nr >= 0 && nr < static_cast<int>(matches.size())) {
            const auto& fm = matches[nr];
            const MenuItem& it = (fm.child_index >= 0) ? ctx->model->items[fm.item_index].children[fm.child_index]
                                                       : ctx->model->items[fm.item_index];
            if (it.enabled) {
                ctx->result.accepted = true;
                ctx->result.shift_held = true;
                ctx->result.chosen_item = it;
                ctx->done = true;
            }
        }
        return 0;
    }
    case WM_KEYDOWN: {
        if (wParam == 'C' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            std::string txt = format_auto_copy_paths(ctx->model->context, ctx->cfg->auto_copy_format);
            if (!txt.empty() && copy_utf8_to_clipboard(hwnd, txt)) {
                ctx->state.auto_copied_badge = true;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        if (wParam == VK_ESCAPE) {
            ctx->done = true;
            return 0;
        }
        if (wParam == VK_SHIFT) {
            if (!ctx->state.shift_held) {
                ctx->state.shift_held = true;
                PopupMetrics m = measure_popup_surface(*ctx->model, *ctx->cfg, ctx->state);
                SetWindowPos(hwnd, nullptr, 0, 0, m.width, m.height, SWP_NOMOVE | SWP_NOZORDER);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        auto matches = filter_menu_items(ctx->model->items, ctx->state.filter_query);
        if (wParam == VK_DOWN || wParam == VK_UP) {
            int dir = (wParam == VK_DOWN) ? 1 : -1;
            int n = static_cast<int>(matches.size());
            if (n > 0) {
                int cur = ctx->state.hover_index;
                for (int step = 0; step < n; ++step) {
                    cur = (cur + dir + n) % n;
                    const auto& fm = matches[cur];
                    const MenuItem& it = (fm.child_index >= 0) ? ctx->model->items[fm.item_index].children[fm.child_index]
                                                               : ctx->model->items[fm.item_index];
                    if (it.kind != ActionKind::Separator && it.enabled) {
                        ctx->state.hover_index = cur;
                        InvalidateRect(hwnd, nullptr, FALSE);
                        break;
                    }
                }
            }
            return 0;
        }
        if (wParam == VK_RETURN && ctx->state.hover_index >= 0 &&
            ctx->state.hover_index < static_cast<int>(matches.size())) {
            const auto& fm = matches[ctx->state.hover_index];
            ctx->result.accepted = true;
            ctx->result.shift_held = ctx->state.shift_held;
            ctx->result.chosen_item = (fm.child_index >= 0) ? ctx->model->items[fm.item_index].children[fm.child_index]
                                                            : ctx->model->items[fm.item_index];
            ctx->done = true;
            return 0;
        }
        if (wParam == VK_BACK && !ctx->state.filter_query.empty()) {
            ctx->state.filter_query.pop_back();
            ctx->state.hover_index = 0;
            PopupMetrics m = measure_popup_surface(*ctx->model, *ctx->cfg, ctx->state);
            SetWindowPos(hwnd, nullptr, 0, 0, m.width, m.height, SWP_NOMOVE | SWP_NOZORDER);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        return 0;
    }
    case WM_KEYUP:
        if (wParam == VK_SHIFT && ctx->state.shift_held) {
            ctx->state.shift_held = false;
            PopupMetrics m = measure_popup_surface(*ctx->model, *ctx->cfg, ctx->state);
            SetWindowPos(hwnd, nullptr, 0, 0, m.width, m.height, SWP_NOMOVE | SWP_NOZORDER);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_CHAR:
        if (ctx->cfg->enable_type_to_filter && wParam >= 32 && wParam < 127) {
            ctx->state.filter_query.push_back(static_cast<char>(wParam));
            ctx->state.hover_index = 0;
            PopupMetrics m = measure_popup_surface(*ctx->model, *ctx->cfg, ctx->state);
            SetWindowPos(hwnd, nullptr, 0, 0, m.width, m.height, SWP_NOMOVE | SWP_NOZORDER);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE) {
            ctx->done = true;
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

PopupSelectionResult show_interactive_popup(HWND owner, const MenuModel& model,
                                            const Config& cfg, int screen_x, int screen_y) {
    static bool registered = false;
    const wchar_t* clsName = L"StarContextPopupWndV1";
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = PopupWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = clsName;
        wc.style = CS_DROPSHADOW;
        RegisterClassExW(&wc);
        registered = true;
    }

    InteractivePopupCtx ctx;
    ctx.model = &model;
    ctx.cfg = &cfg;
    ctx.theme = &resolve_theme(cfg.theme_id);
    ctx.state.shift_held = model.context.shift_held || ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0);
    ctx.state.hover_index = 0;

    // UX Tweak: Auto-copy highlighted file path when opening menu if enabled
    if (cfg.auto_copy_on_highlight) {
        if (auto_copy_selection_if_allowed(owner, model.context, cfg)) {
            ctx.state.auto_copied_badge = true;
        }
    }

    PopupMetrics m = measure_popup_surface(model, cfg, ctx.state);

    // Clamp to screen work area and flip quick-action strip to bottom if spawning near bottom edge!
    int scrW = GetSystemMetrics(SM_CXSCREEN);
    int scrH = GetSystemMetrics(SM_CYSCREEN);
    int x = screen_x;
    int y = screen_y;
    if (x + m.width > scrW - 8) x = std::max(8, scrW - m.width - 8);
    if (y + m.height > scrH - 8) {
        y = std::max(8, screen_y - m.height);
        if (cfg.smart_edge_flip) ctx.state.strip_at_bottom = true;
    }

    HWND hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        clsName, L"StarContext Menu",
        WS_POPUP,
        x, y, m.width, m.height,
        owner, nullptr, GetModuleHandleW(nullptr), &ctx);

    if (!hwnd) return {};

    apply_dwm_styling(hwnd, *ctx.theme, true);
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);

    MSG msg{};
    while (!ctx.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    DestroyWindow(hwnd);
    return ctx.result;
}

} // namespace starctx
