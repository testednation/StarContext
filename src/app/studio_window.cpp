#include "studio_window.h"
#include "popup_window.h"
#include "themes.h"
#include "builtin_actions.h"
#include "../common/version.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <vector>

namespace starctx {

static void fill_rr(HDC hdc, const RECT& rc, int r, COLORREF fill, COLORREF border, bool draw_border = true) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = draw_border ? CreatePen(PS_SOLID, 1, border) : static_cast<HPEN>(GetStockObject(NULL_PEN));
    HGDIOBJ ob = SelectObject(hdc, br);
    HGDIOBJ op = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, r, r);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    if (draw_border) DeleteObject(pen);
}

void populate_demo_profiler_if_sparse(ShellProfiler& profiler) {
    if (profiler.entries().size() >= 4) return;
    profiler.record("7-Zip Shell Extension", "{23170F69-40C1-278A-1000-000100020000}", "C:\\Program Files\\7-Zip\\7-zip.dll", "All Files (*)", 18, false);
    profiler.record("OneDrive Cloud Sync", "{CB3D0F55-BC2C-4C1A-85ED-23ED75B5106B}", "FileSyncShell64.dll", "All Files (*)", 285, true);
    profiler.record("Windows Terminal (MSIX)", "{9F156763-7844-4DC4-B2B1-901F640F5155}", "WindowsTerminalShellExt.dll", "Folder Background", 14, true);
    profiler.record("Git for Windows Shell", "{CA586C80-7C84-4B88-8537-726724DF6929}", "git_shell_ext64.dll", "Folder", 42, false);
    profiler.record("Dropbox Overlay & Menu", "{ECD97DE5-3C8F-4ACB-AEEE-CCAB78F7711C}", "DropboxExt64.dll", "All Files (*)", 364, false);
    profiler.record("StarCopy Fast Engine", "{7A8F21D0-45B1-4E2A-9B01-57A2C0B90101}", "StarCopyShell64.dll", "All Files (*)", 6, false);
    profiler.record("Adobe Acrobat Context", "{A6595CD1-BF77-430A-A452-18696685F7C7}", "ContextMenuShim64.dll", "All Files (*)", 198, false);
}

MenuModel build_simulated_menu_model(const StudioAppState& st) {
    MenuModel model;
    auto& ctx = model.context;
    ctx.active_local_shell = st.shell_info.active_shell_exe.empty() ? "StarDesktop.exe" : st.shell_info.active_shell_exe;
    ctx.shift_held = st.preview_shift_held;

    switch (st.sim_context_idx) {
    case 1:
        ctx.kind = ContextKind::MultiFile;
        for (int i = 1; i <= 24; ++i) ctx.paths.push_back("D:\\Projects\\Assets\\frame_" + std::to_string(i) + ".png");
        ctx.directory = "D:\\Projects\\Assets";
        ctx.host_process = "TotalCmd64.exe";
        ctx.total_bytes = 48ull * 1024 * 1024;
        break;
    case 2:
        ctx.kind = ContextKind::Background;
        ctx.directory = "C:\\Users\\Dev\\Workspace\\StarContext";
        ctx.host_process = "explorer.exe";
        ctx.is_git_repo = true;
        break;
    case 3:
        ctx.kind = ContextKind::Desktop;
        ctx.directory = "C:\\Users\\Dev\\Desktop";
        ctx.host_process = "StarDesktop.exe";
        break;
    case 4:
        ctx.kind = ContextKind::Folder;
        ctx.paths = {"C:\\Users\\Dev\\Workspace\\StarContext"};
        ctx.directory = "C:\\Users\\Dev\\Workspace\\StarContext";
        ctx.host_process = "ModernShell.exe";
        ctx.is_git_repo = true;
        break;
    default:
        ctx.kind = ContextKind::File;
        ctx.paths = {"C:\\Downloads\\StarContext-" STARCONTEXT_VERSION_STR "-Setup.exe"};
        ctx.directory = "C:\\Downloads";
        ctx.host_process = st.shell_info.is_custom_local_shell ? st.shell_info.active_shell_exe : "StarDesktop.exe";
        ctx.total_bytes = 14892032;
        ctx.is_git_repo = true;
        break;
    }

    auto native_items = build_native_items_for_paths(ctx, &model.total_enum_ms);
    st.cfg.apply_rules_and_merge(model, native_items);
    return model;
}

struct HitRect {
    RECT rc;
    int id;
};

static std::vector<HitRect> g_studio_hits;

enum StudioHitId {
    HIT_TAB_DESIGNER = 100,
    HIT_TAB_PROFILER = 101,
    HIT_TAB_SHELLS   = 102,
    HIT_TAB_UX_XP    = 103,
    HIT_BTN_TEST_POPUP = 200,
    HIT_BTN_SAVE_CFG   = 201,
    HIT_BTN_WIN11_UNIF = 202,
    HIT_TOGGLE_SHIFT   = 203,
    HIT_TOGGLE_STRIP   = 204,
    HIT_TOGGLE_HEADER  = 205,
    HIT_TOGGLE_FILTER  = 206,
    HIT_TOGGLE_COMPACT = 207,
    HIT_TOGGLE_BADGES  = 208,
    HIT_UX_AUTOCOPY    = 209,
    HIT_UX_CLIPGUARD   = 210,
    HIT_UX_HDRCOPY     = 211,
    HIT_UX_MIDSHIFT    = 212,
    HIT_UX_HOVERSUB    = 213,
    HIT_UX_EDGEFLIP    = 214,
    HIT_UX_WOW64       = 215,
    HIT_UX_DWELL       = 216,
    HIT_SCOPE_BASE     = 300, // 300..304
    HIT_THEME_BASE     = 400, // 400..405
    HIT_SIM_BASE       = 500, // 500..504
    HIT_COPYFMT_BASE   = 600, // 600..603
};

void draw_studio_surface(HDC hdc, int width, int height, const StudioAppState& st) {
    g_studio_hits.clear();
    const ThemePalette& theme = resolve_theme(st.cfg.theme_id);

    // Fill background
    RECT full = {0, 0, width, height};
    HBRUSH bgBr = CreateSolidBrush(theme.bg_window);
    FillRect(hdc, &full, bgBr);
    DeleteObject(bgBr);

    SetBkMode(hdc, TRANSPARENT);
    const wchar_t* face = ui_font_face();
    const wchar_t* mono = mono_font_face();
    HFONT fH1    = CreateFontW(-22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
    HFONT fH2    = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
    HFONT fBody  = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
    HFONT fBold  = CreateFontW(-13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
    HFONT fSmall = CreateFontW(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
    HFONT fMono  = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, mono);
    HGDIOBJ oldFont = SelectObject(hdc, fBody);

    // ================= TOP HEADER BAR =================
    RECT hdr = {0, 0, width, 68};
    HBRUSH hdrBr = CreateSolidBrush(theme.bg_surface);
    FillRect(hdc, &hdr, hdrBr);
    DeleteObject(hdrBr);
    HPEN sepPen = CreatePen(PS_SOLID, 1, theme.border);
    HGDIOBJ oldPen = SelectObject(hdc, sepPen);
    MoveToEx(hdc, 0, 68, nullptr); LineTo(hdc, width, 68);
    SelectObject(hdc, oldPen);
    DeleteObject(sepPen);

    // Brand badge
    RECT logoBox = {20, 15, 56, 51};
    fill_rr(hdc, logoBox, 10, theme.accent_soft, theme.accent, true);
    SelectObject(hdc, fH2);
    SetTextColor(hdc, theme.accent);
    DrawTextW(hdc, L"SC", -1, &logoBox, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    RECT titleRc = {68, 12, 420, 40};
    SelectObject(hdc, fH1);
    SetTextColor(hdc, theme.text_primary);
    DrawTextW(hdc, L"StarContext Studio", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    RECT subRc = {68, 40, width - 452, 58};
    SelectObject(hdc, fSmall);
    SetTextColor(hdc, theme.text_secondary);
    std::string shellLine = "v" STARCONTEXT_VERSION_STR " by " STARCONTEXT_PUBLISHER
                            "  |  " + std::string(build_arch_label()) +
                            "  |  Local Shell: " +
                            (st.shell_info.active_shell_exe.empty() ? std::string("explorer.exe") : st.shell_info.active_shell_exe);
    std::wstring wShellLine = utf8_to_wide(shellLine);
    DrawTextW(hdc, wShellLine.c_str(), -1, &subRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    // Active status pill
    RECT statusPill = {width - 438, 18, width - 270, 48};
    fill_rr(hdc, statusPill, 8, theme.badge_ok_bg, theme.badge_ok_fg, true);
    SelectObject(hdc, fBold);
    SetTextColor(hdc, theme.badge_ok_fg);
    DrawTextW(hdc, L"LOCAL SHELL HOOK: ON", -1, &statusPill, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Test Live Popup button
    RECT btnTest = {width - 256, 18, width - 128, 48};
    fill_rr(hdc, btnTest, 8, theme.accent, theme.accent, false);
    g_studio_hits.push_back({btnTest, HIT_BTN_TEST_POPUP});
    SelectObject(hdc, fBold);
    SetTextColor(hdc, theme.is_dark ? RGB(10, 14, 22) : RGB(255, 255, 255));
    DrawTextW(hdc, L"Test Live Popup", -1, &btnTest, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Save Config button
    RECT btnSave = {width - 116, 18, width - 20, 48};
    fill_rr(hdc, btnSave, 8, theme.bg_panel, theme.border, true);
    g_studio_hits.push_back({btnSave, HIT_BTN_SAVE_CFG});
    SetTextColor(hdc, theme.text_primary);
    DrawTextW(hdc, L"Save INI", -1, &btnSave, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // ================= TAB STRIP (4 TABS) =================
    const wchar_t* tabs[4] = {
        L"1. Menu Designer & Simulator",
        L"2. Extension Latency Profiler",
        L"3. Local Shell & Hook Scope",
        L"4. UX Tweaks & XP / 32-bit"
    };
    int tx = 20;
    for (int i = 0; i < 4; ++i) {
        int tw = 210;
        RECT trc = {tx, 82, tx + tw, 114};
        bool active = (static_cast<int>(st.active_tab) == i);
        fill_rr(hdc, trc, 8, active ? theme.accent_soft : theme.bg_surface, active ? theme.accent : theme.border, true);
        g_studio_hits.push_back({trc, HIT_TAB_DESIGNER + i});
        SelectObject(hdc, active ? fBold : fSmall);
        SetTextColor(hdc, active ? theme.accent : theme.text_secondary);
        DrawTextW(hdc, tabs[i], -1, &trc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        tx += tw + 8;
    }

    // ================= MAIN TWO-COLUMN BODY =================
    int leftW = width - 436;
    RECT leftPanel = {20, 128, 20 + leftW, height - 42};
    fill_rr(hdc, leftPanel, 12, theme.bg_surface, theme.border, true);

    RECT rightPanel = {leftPanel.right + 18, 128, width - 20, height - 42};
    fill_rr(hdc, rightPanel, 12, theme.bg_panel, theme.border, true);

    // Helper for custom dark-mode checkbox row
    auto draw_toggle = [&](int x, int y, int w, const wchar_t* label, const wchar_t* desc, bool checked, int hitId) {
        RECT box = {x, y, x + w, y + 40};
        fill_rr(hdc, box, 8, theme.bg_panel, checked ? theme.accent : theme.border, true);
        g_studio_hits.push_back({box, hitId});

        RECT chk = {x + 12, y + 11, x + 30, y + 29};
        fill_rr(hdc, chk, 5, checked ? theme.accent : theme.bg_search, checked ? theme.accent : theme.border, true);
        if (checked) {
            SelectObject(hdc, fBold);
            SetTextColor(hdc, theme.is_dark ? RGB(10, 14, 22) : RGB(255, 255, 255));
            DrawTextW(hdc, L"X", -1, &chk, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }

        RECT lrc = {x + 40, y + 4, x + w - 10, y + 21};
        SelectObject(hdc, fBold);
        SetTextColor(hdc, theme.text_primary);
        DrawTextW(hdc, label, -1, &lrc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        RECT drc = {x + 40, y + 21, x + w - 10, y + 37};
        SelectObject(hdc, fSmall);
        SetTextColor(hdc, theme.text_secondary);
        DrawTextW(hdc, desc, -1, &drc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    };

    // ================= LEFT PANEL CONTENT BY TAB =================
    int px = leftPanel.left + 18;
    int py = leftPanel.top + 16;
    int pw = (leftPanel.right - leftPanel.left) - 36;

    if (st.active_tab == StudioTab::MenuDesigner) {
        RECT sec1 = {px, py, px + pw, py + 24};
        SelectObject(hdc, fH2);
        SetTextColor(hdc, theme.text_primary);
        DrawTextW(hdc, L"Context Simulator  (Click to preview any Windows or Local Shell target)", -1, &sec1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        py += 30;

        const wchar_t* sims[5] = {L"Single File", L"24 Files (Bypass 15)", L"Folder Background", L"Local Shell Desktop", L"Git Repo Folder"};
        int sx = px;
        int sw = (pw - 32) / 5;
        for (int i = 0; i < 5; ++i) {
            RECT sbtn = {sx, py, sx + sw, py + 32};
            bool sel = (st.sim_context_idx == i);
            fill_rr(hdc, sbtn, 7, sel ? theme.accent : theme.bg_panel, sel ? theme.accent : theme.border, true);
            g_studio_hits.push_back({sbtn, HIT_SIM_BASE + i});
            SelectObject(hdc, sel ? fBold : fSmall);
            SetTextColor(hdc, sel ? (theme.is_dark ? RGB(10, 14, 22) : RGB(255, 255, 255)) : theme.text_primary);
            DrawTextW(hdc, sims[i], -1, &sbtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            sx += sw + 8;
        }
        py += 46;

        // Theme Picker
        RECT sec2 = {px, py, px + pw, py + 24};
        SelectObject(hdc, fH2);
        SetTextColor(hdc, theme.text_primary);
        DrawTextW(hdc, L"Visual Theme Engine  (6 Built-In + Auto System Dark/Light)", -1, &sec2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        py += 28;

        const auto& themes = all_themes();
        int tx2 = px;
        int tw2 = (pw - 20) / 3;
        for (int i = 0; i < static_cast<int>(themes.size()) && i < 6; ++i) {
            int col = i % 3;
            int row = i / 3;
            RECT tbtn = {tx2 + col * (tw2 + 10), py + row * 38, tx2 + col * (tw2 + 10) + tw2, py + row * 38 + 32};
            bool sel = (themes[i].id == theme.id);
            fill_rr(hdc, tbtn, 7, sel ? theme.accent_soft : theme.bg_panel, sel ? theme.accent : theme.border, true);
            g_studio_hits.push_back({tbtn, HIT_THEME_BASE + i});
            // Swatch dot
            RECT swDot = {tbtn.left + 10, tbtn.top + 8, tbtn.left + 26, tbtn.bottom - 8};
            fill_rr(hdc, swDot, 4, themes[i].accent, themes[i].border, true);
            RECT tLbl = {tbtn.left + 34, tbtn.top, tbtn.right - 8, tbtn.bottom};
            SelectObject(hdc, sel ? fBold : fSmall);
            SetTextColor(hdc, sel ? theme.accent : theme.text_primary);
            std::wstring wt = utf8_to_wide(themes[i].name);
            DrawTextW(hdc, wt.c_str(), -1, &tLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        py += 88;

        // Core Pain-Point Fixes (2-column toggle grid)
        RECT sec3 = {px, py, px + pw, py + 24};
        SelectObject(hdc, fH2);
        SetTextColor(hdc, theme.text_primary);
        DrawTextW(hdc, L"Windows Context Menu Fixes & Power Features", -1, &sec3, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        py += 30;

        int cw = (pw - 12) / 2;
        draw_toggle(px, py, cw, L"Unified Win11 Single-Tier Menu", L"Eliminate 'Show more options' and merge legacy + MSIX verbs", st.cfg.unified_win11_menu, HIT_BTN_WIN11_UNIF);
        draw_toggle(px + cw + 12, py, cw, L"Live Shift-Key Morphing Preview", L"Hold Shift to morph Delete->Permanent, Open->Admin in-place", st.preview_shift_held, HIT_TOGGLE_SHIFT);
        py += 48;
        draw_toggle(px, py, cw, L"Customizable Quick-Action Strip", L"Cut/Copy/Paste/Rename/Path/Delete/Props icon dock", st.cfg.show_icon_strip, HIT_TOGGLE_STRIP);
        draw_toggle(px + cw + 12, py, cw, L"Selection Summary & Shell Header", L"Displays file count, total bytes & active local shell host", st.cfg.show_header_summary, HIT_TOGGLE_HEADER);
        py += 48;
        draw_toggle(px, py, cw, L"Instant Type-to-Filter Search", L"Start typing immediately after right-click to fuzzy-match", st.cfg.enable_type_to_filter, HIT_TOGGLE_FILTER);
        draw_toggle(px + cw + 12, py, cw, L"Slow Extension Latency Badges", L"Flags >120ms handlers and quarantines slow cloud shells", st.cfg.show_latency_badges, HIT_TOGGLE_BADGES);
        py += 54;

        // Compact Extension Latency Summary Mini-Card at bottom of Designer tab
        RECT card = {px, py, px + pw, leftPanel.bottom - 16};
        fill_rr(hdc, card, 9, theme.bg_panel, theme.border, true);
        RECT ch = {card.left + 12, card.top + 8, card.right - 12, card.top + 26};
        SelectObject(hdc, fBold);
        SetTextColor(hdc, theme.accent);
        DrawTextW(hdc, L"Live Shell Extension Latency Guard  (120ms Timeout Budget  -  Async Quarantine Active)", -1, &ch, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        auto sorted = st.profiler.sorted_by_latency();
        int ry = card.top + 32;
        for (size_t i = 0; i < sorted.size() && ry + 20 < card.bottom - 6; ++i) {
            const auto& e = sorted[i];
            bool slow = (e.peak_ms > st.cfg.extension_timeout_ms);
            RECT rname = {card.left + 12, ry, card.left + 250, ry + 18};
            SelectObject(hdc, fSmall);
            SetTextColor(hdc, theme.text_primary);
            std::wstring wn = utf8_to_wide(e.name + (e.is_msix ? " [MSIX]" : " [COM]"));
            DrawTextW(hdc, wn.c_str(), -1, &rname, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

            // Visual latency bar
            int barX = card.left + 260;
            int barMaxW = (card.right - card.left) - 430;
            int fillW = std::max(8, std::min(barMaxW, static_cast<int>((e.peak_ms * barMaxW) / 400)));
            RECT barBg = {barX, ry + 4, barX + barMaxW, ry + 14};
            RECT barFg = {barX, ry + 4, barX + fillW, ry + 14};
            fill_rr(hdc, barBg, 4, theme.bg_search, theme.border, false);
            fill_rr(hdc, barFg, 4, slow ? theme.badge_warn_fg : theme.badge_ok_fg, theme.border, false);

            char mbuf[64];
            std::snprintf(mbuf, sizeof(mbuf), "%3u ms  %s", e.peak_ms, slow ? "QUARANTINED" : "FAST");
            RECT rms = {barX + barMaxW + 10, ry, card.right - 10, ry + 18};
            SetTextColor(hdc, slow ? theme.badge_warn_fg : theme.badge_ok_fg);
            std::wstring wm = utf8_to_wide(mbuf);
            DrawTextW(hdc, wm.c_str(), -1, &rms, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            ry += 22;
        }
    } else if (st.active_tab == StudioTab::ExtensionProfiler) {
        RECT sec = {px, py, px + pw, py + 26};
        SelectObject(hdc, fH2);
        SetTextColor(hdc, theme.text_primary);
        DrawTextW(hdc, L"Shell Extension Latency Profiler & Tamer  (COM IContextMenu + Win11 MSIX)", -1, &sec, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        py += 34;

        auto sorted = st.profiler.sorted_by_latency();
        for (const auto& e : sorted) {
            if (py + 44 > leftPanel.bottom - 12) break;
            bool slow = (e.peak_ms > st.cfg.extension_timeout_ms);
            RECT row = {px, py, px + pw, py + 40};
            fill_rr(hdc, row, 8, theme.bg_panel, slow ? theme.badge_warn_fg : theme.border, true);

            RECT nrc = {row.left + 12, row.top + 4, row.right - 160, row.top + 21};
            SelectObject(hdc, fBold);
            SetTextColor(hdc, theme.text_primary);
            std::wstring wn = utf8_to_wide(e.name + "   [" + e.scope + "]");
            DrawTextW(hdc, wn.c_str(), -1, &nrc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

            RECT prc = {row.left + 12, row.top + 21, row.right - 160, row.bottom - 3};
            SelectObject(hdc, fSmall);
            SetTextColor(hdc, theme.text_secondary);
            std::wstring wp = utf8_to_wide(e.clsid + "  -  " + e.dll_path);
            DrawTextW(hdc, wp.c_str(), -1, &prc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

            RECT brc = {row.right - 148, row.top + 8, row.right - 10, row.bottom - 8};
            fill_rr(hdc, brc, 6, slow ? theme.badge_warn_bg : theme.badge_ok_bg, slow ? theme.badge_warn_fg : theme.badge_ok_fg, false);
            SelectObject(hdc, fBold);
            SetTextColor(hdc, slow ? theme.badge_warn_fg : theme.badge_ok_fg);
            char buf[48];
            std::snprintf(buf, sizeof(buf), "%u ms  %s", e.peak_ms, slow ? "QUARANTINE" : "ALLOW");
            std::wstring wb = utf8_to_wide(buf);
            DrawTextW(hdc, wb.c_str(), -1, &brc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            py += 48;
        }
    } else if (st.active_tab == StudioTab::LocalShellHooks) {
        RECT sec = {px, py, px + pw, py + 26};
        SelectObject(hdc, fH2);
        SetTextColor(hdc, theme.text_primary);
        DrawTextW(hdc, L"Local Shell, File Dialog & Global Hook Targeting  (Not Limited to explorer.exe)", -1, &sec, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        py += 34;

        const wchar_t* sLabels[5] = {
            L"Active Local Shell (Winlogon\\Shell & GetShellWindow)",
            L"Windows Explorer (explorer.exe Desktop, Folder, Taskbar)",
            L"Open / Save Common File Dialogs (IFileDialog / #32770)",
            L"Third-Party File Managers (TotalCmd, DOpus, OneCommander, QTTabBar)",
            L"All Shell-Hosted Menus (Global TrackPopupMenuEx interception)"
        };
        const wchar_t* sDescs[5] = {
            L"Automatically detects StarDesktop.exe, ModernShell.exe, Cairo, or any custom shell",
            L"Replaces classic & Win11 XAML menus cleanly with Ctrl+Alt escape hatch",
            L"Brings unified menu + search + copy path inside Notepad/Browser/IDE file pickers",
            L"Allowlisted power file managers without touching games or anti-cheat processes",
            L"Universal mode: replaces shell menus across all non-denylisted user applications"
        };
        unsigned int flags[5] = {SC_SCOPE_LOCAL_SHELL, SC_SCOPE_EXPLORER, SC_SCOPE_FILE_DIALOGS, SC_SCOPE_THIRD_PARTY_FM, SC_SCOPE_ALL_SHELL_MENUS};
        for (int i = 0; i < 5; ++i) {
            draw_toggle(px, py, pw, sLabels[i], sDescs[i], (st.cfg.hook_scope & flags[i]) != 0, HIT_SCOPE_BASE + i);
            py += 48;
        }

        // Direct Local Shell C SDK Integration box
        py += 8;
        RECT sdkBox = {px, py, px + pw, leftPanel.bottom - 16};
        fill_rr(hdc, sdkBox, 8, theme.bg_search, theme.border, true);
        RECT sdkHdr = {sdkBox.left + 12, sdkBox.top + 8, sdkBox.right - 12, sdkBox.top + 26};
        SelectObject(hdc, fBold);
        SetTextColor(hdc, theme.accent);
        DrawTextW(hdc, L"Direct Local Shell SDK (Zero-Injection C ABI & CLI Invocation)", -1, &sdkHdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        RECT sdkCode = {sdkBox.left + 12, sdkBox.top + 28, sdkBox.right - 12, sdkBox.bottom - 8};
        SelectObject(hdc, fMono);
        SetTextColor(hdc, theme.text_primary);
        DrawTextW(hdc,
                  L"// Direct C API for StarDesktop / ModernShell / custom local shells:\n"
                  L"StarContext_ShowForPathsW(hwnd, paths, count, pt.x, pt.y, STARCTX_SHOW_DEFAULT);\n"
                  L"StarContext_TrackPopupMenuEx(hMenu, flags, pt.x, pt.y, hwnd, nullptr);\n"
                  L"// Or invoke from any local shell / terminal / hotkey:\n"
                  L"StarContext.exe --show \"C:\\path\\to\\file.exe\" --at 640,360",
                  -1, &sdkCode, DT_LEFT | DT_TOP | DT_NOPREFIX);
    } else {
        // Tab 4: UX Tweaks & 32-bit / Windows XP SP3 Support
        RECT sec1 = {px, py, px + pw, py + 24};
        SelectObject(hdc, fH2);
        SetTextColor(hdc, theme.text_primary);
        DrawTextW(hdc, L"Auto-Copy File Path on Highlight & Clipboard UX Tweaks", -1, &sec1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        py += 30;

        int cw = (pw - 12) / 2;
        draw_toggle(px, py, cw,
                    L"Auto-Copy File Path on Highlight",
                    L"Copies highlighted file path in Explorer, Local Shell & popup automatically",
                    st.cfg.auto_copy_on_highlight, HIT_UX_AUTOCOPY);
        draw_toggle(px + cw + 12, py, cw,
                    L"Smart Clipboard Guard (Protect Text)",
                    L"Only auto-replaces empty or path clipboards; never clobbers copied text",
                    st.cfg.auto_copy_preserve_non_paths, HIT_UX_CLIPGUARD);
        py += 48;

        // Auto-Copy Path Format pills + Dwell Delay button
        RECT fmtLbl = {px, py + 6, px + 150, py + 26};
        SelectObject(hdc, fBold);
        SetTextColor(hdc, theme.text_secondary);
        DrawTextW(hdc, L"Auto-Copy Format:", -1, &fmtLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        const wchar_t* fmts[4] = {L"Windows Path", L"Quoted Path", L"POSIX / WSL", L"Filename Only"};
        int fx = px + 148;
        int fw = 126;
        for (int i = 0; i < 4; ++i) {
            RECT fbtn = {fx, py, fx + fw, py + 30};
            bool sel = (static_cast<int>(st.cfg.auto_copy_format) == i);
            fill_rr(hdc, fbtn, 6, sel ? theme.accent : theme.bg_panel, sel ? theme.accent : theme.border, true);
            g_studio_hits.push_back({fbtn, HIT_COPYFMT_BASE + i});
            SelectObject(hdc, sel ? fBold : fSmall);
            SetTextColor(hdc, sel ? (theme.is_dark ? RGB(10, 14, 22) : RGB(255, 255, 255)) : theme.text_primary);
            DrawTextW(hdc, fmts[i], -1, &fbtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            fx += fw + 6;
        }
        RECT dwellBtn = {fx + 4, py, px + pw, py + 30};
        fill_rr(hdc, dwellBtn, 6, theme.accent_soft, theme.accent, true);
        g_studio_hits.push_back({dwellBtn, HIT_UX_DWELL});
        char dwBuf[48];
        std::snprintf(dwBuf, sizeof(dwBuf), "Dwell: %ums", st.cfg.auto_copy_dwell_ms);
        SelectObject(hdc, fBold);
        SetTextColor(hdc, theme.accent);
        std::wstring wdw = utf8_to_wide(dwBuf);
        DrawTextW(hdc, wdw.c_str(), -1, &dwellBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        py += 42;

        // Additional Power UX Tweaks (2-column grid)
        draw_toggle(px, py, cw,
                    L"Click Header to Copy Path (Ctrl+C)",
                    L"Left-click popup header to copy path; Shift+Click copies filename only",
                    st.cfg.click_header_copies_path, HIT_UX_HDRCOPY);
        draw_toggle(px + cw + 12, py, cw,
                    L"Middle-Click Runs Shift / Admin Verb",
                    L"Middle-click any menu item to invoke its elevated / Shift-morphed action",
                    st.cfg.middle_click_runs_shift_verb, HIT_UX_MIDSHIFT);
        py += 48;

        draw_toggle(px, py, cw,
                    L"Hover-to-Open Submenus (160ms)",
                    L"Smooth cascading submenu hover trigger with keyboard navigation",
                    st.cfg.hover_opens_submenus, HIT_UX_HOVERSUB);
        draw_toggle(px + cw + 12, py, cw,
                    L"Smart Screen-Edge Strip Flip",
                    L"Flips quick-action icon bar to bottom when spawning near screen bottom",
                    st.cfg.smart_edge_flip, HIT_UX_EDGEFLIP);
        py += 48;

        draw_toggle(px, py, cw,
                    L"Compact / Classic XP Density Mode",
                    L"Tighter row height (26px) & narrower popup ideal for XP / power users",
                    st.cfg.compact_density, HIT_TOGGLE_COMPACT);
        draw_toggle(px + cw + 12, py, cw,
                    L"WoW64 32-Bit Hook Bridge (x86 Apps)",
                    L"Spawns StarContext-x86.exe worker on x64 Windows to hook 32-bit apps",
                    st.cfg.enable_wow64_32bit_bridge, HIT_UX_WOW64);
        py += 54;

        // 32-bit & Windows XP SP3 Architecture Support Card
        RECT xpCard = {px, py, px + pw, leftPanel.bottom - 16};
        fill_rr(hdc, xpCard, 9, theme.bg_panel, theme.border, true);
        RECT xpHdr = {xpCard.left + 12, xpCard.top + 8, xpCard.right - 12, xpCard.top + 26};
        SelectObject(hdc, fBold);
        SetTextColor(hdc, theme.accent);
        DrawTextW(hdc, L"Native 32-Bit (x86) & Windows XP SP3 (Subsystem 5.01) Architecture Matrix", -1, &xpHdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        const wchar_t* rows[3][3] = {
            {L"Win64 (x64)",       L"StarContext.exe + StarContextHook64.dll",     L"Vista - Win11 x64 | Zero-Dep + WoW64 Bridge"},
            {L"Win32 (x86)",       L"StarContext-x86.exe + StarContextHook32.dll", L"Vista - Win11 32-bit & WoW64 32-bit Shell Apps"},
            {L"Windows XP SP3+",   L"StarContext-xp.exe + StarContextHookXP.dll",  L"Subsystem 5.01 | Tahoma Font | Zero Vista+ Imports"}
        };
        int ry = xpCard.top + 32;
        for (int i = 0; i < 3 && ry + 22 < xpCard.bottom - 4; ++i) {
            RECT c1 = {xpCard.left + 12, ry, xpCard.left + 140, ry + 20};
            fill_rr(hdc, c1, 5, theme.badge_ok_bg, theme.badge_ok_fg, false);
            SelectObject(hdc, fBold);
            SetTextColor(hdc, theme.badge_ok_fg);
            DrawTextW(hdc, rows[i][0], -1, &c1, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            RECT c2 = {xpCard.left + 150, ry, xpCard.left + 445, ry + 20};
            SelectObject(hdc, fMono);
            SetTextColor(hdc, theme.text_primary);
            DrawTextW(hdc, rows[i][1], -1, &c2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            RECT c3 = {xpCard.left + 450, ry, xpCard.right - 10, ry + 20};
            SelectObject(hdc, fSmall);
            SetTextColor(hdc, theme.text_secondary);
            DrawTextW(hdc, rows[i][2], -1, &c3, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            ry += 28;
        }
    }

    // ================= RIGHT PANEL: LIVE UNIFIED POPUP PREVIEW =================
    RECT rHdr = {rightPanel.left + 14, rightPanel.top + 12, rightPanel.right - 14, rightPanel.top + 34};
    SelectObject(hdc, fH2);
    SetTextColor(hdc, theme.text_primary);
    DrawTextW(hdc, L"Live Unified Popup Preview", -1, &rHdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    RECT rSub = {rightPanel.left + 14, rightPanel.top + 34, rightPanel.right - 14, rightPanel.top + 50};
    SelectObject(hdc, fSmall);
    SetTextColor(hdc, theme.text_secondary);
    DrawTextW(hdc, L"Pixel-exact renderer used by Explorer & Local Shells", -1, &rSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    MenuModel model = build_simulated_menu_model(st);
    PopupRenderState pstate;
    pstate.hover_index = 0;
    pstate.hover_pin = 4; // Highlight Copy Path in icon strip
    pstate.shift_held = st.preview_shift_held;
    pstate.filter_query = st.preview_filter;
    pstate.auto_copied_badge = st.cfg.auto_copy_on_highlight;
    PopupMetrics pm = measure_popup_surface(model, st.cfg, pstate);

    int availW = static_cast<int>(rightPanel.right - rightPanel.left) - 24;
    int availH = static_cast<int>(rightPanel.bottom - rightPanel.top) - 72;
    int drawW = std::min(pm.width, availW);
    int drawH = std::min(pm.height, availH);
    int popX = rightPanel.left + ((rightPanel.right - rightPanel.left) - drawW) / 2;
    int popY = rightPanel.top + 58;
    RECT popRc = {popX, popY, popX + drawW, popY + drawH};

    // Subtle elevation drop shadow behind preview popup
    RECT shRc = {popRc.left + 4, popRc.top + 6, popRc.right + 4, popRc.bottom + 6};
    fill_rr(hdc, shRc, 12, RGB(8, 10, 14), RGB(8, 10, 14), false);

    draw_popup_surface(hdc, popRc, model, st.cfg, theme, pstate);

    // ================= BOTTOM STATUS BAR =================
    RECT foot = {0, height - 30, width, height};
    HBRUSH fBr = CreateSolidBrush(theme.bg_surface);
    FillRect(hdc, &foot, fBr);
    DeleteObject(fBr);
    RECT footTxt = {20, height - 28, width - 20, height - 4};
    SelectObject(hdc, fSmall);
    SetTextColor(hdc, theme.text_secondary);
    std::wstring wStat = utf8_to_wide(st.status_banner + "   |   Escape Hatch: Hold Ctrl+Alt+RightClick for native Windows menu");
    DrawTextW(hdc, wStat.c_str(), -1, &footTxt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, oldFont);
    DeleteObject(fH1);
    DeleteObject(fH2);
    DeleteObject(fBody);
    DeleteObject(fBold);
    DeleteObject(fSmall);
    DeleteObject(fMono);
}

bool render_studio_screenshot_bmp(const std::string& out_bmp_path, const StudioAppState& st, int width, int height) {
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height; // top-down DIB
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screenDc = GetDC(nullptr);
    HDC memDc = CreateCompatibleDC(screenDc);
    HBITMAP hBmp = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!hBmp || !bits) {
        if (memDc) DeleteDC(memDc);
        if (screenDc) ReleaseDC(nullptr, screenDc);
        return false;
    }

    HGDIOBJ old = SelectObject(memDc, hBmp);
    draw_studio_surface(memDc, width, height, st);
    GdiFlush();

    // Write standard bottom-up 24-bit BMP for universal PNG conversion compatibility
    std::ofstream ofs(out_bmp_path, std::ios::binary | std::ios::trunc);
    bool ok = false;
    if (ofs) {
        uint32_t rowStride = static_cast<uint32_t>((width * 3 + 3) & ~3);
        uint32_t imgSize = rowStride * static_cast<uint32_t>(height);
        BITMAPFILEHEADER bfh{};
        bfh.bfType = 0x4D42; // 'BM'
        bfh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
        bfh.bfSize = bfh.bfOffBits + imgSize;

        BITMAPINFOHEADER bih{};
        bih.biSize = sizeof(BITMAPINFOHEADER);
        bih.biWidth = width;
        bih.biHeight = height;
        bih.biPlanes = 1;
        bih.biBitCount = 24;
        bih.biCompression = BI_RGB;
        bih.biSizeImage = imgSize;

        ofs.write(reinterpret_cast<const char*>(&bfh), sizeof(bfh));
        ofs.write(reinterpret_cast<const char*>(&bih), sizeof(bih));

        const auto* src = static_cast<const uint8_t*>(bits);
        std::vector<uint8_t> row(rowStride, 0);
        for (int y = height - 1; y >= 0; --y) {
            const uint8_t* srow = src + static_cast<size_t>(y) * static_cast<size_t>(width) * 4;
            for (int x = 0; x < width; ++x) {
                row[x * 3 + 0] = srow[x * 4 + 0]; // B
                row[x * 3 + 1] = srow[x * 4 + 1]; // G
                row[x * 3 + 2] = srow[x * 4 + 2]; // R
            }
            ofs.write(reinterpret_cast<const char*>(row.data()), rowStride);
        }
        ok = ofs.good();
    }

    SelectObject(memDc, old);
    DeleteObject(hBmp);
    DeleteDC(memDc);
    ReleaseDC(nullptr, screenDc);
    return ok;
}

namespace {

LRESULT CALLBACK StudioWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* st = reinterpret_cast<StudioAppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return TRUE;
    }
    if (!st) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        draw_studio_surface(mem, rc.right, rc.bottom, *st);
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        POINT pt = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
        for (const auto& hr : g_studio_hits) {
            if (!PtInRect(&hr.rc, pt)) continue;
            int id = hr.id;
            if (id >= HIT_TAB_DESIGNER && id <= HIT_TAB_UX_XP) {
                st->active_tab = static_cast<StudioTab>(id - HIT_TAB_DESIGNER);
            } else if (id >= HIT_SIM_BASE && id < HIT_SIM_BASE + 5) {
                st->sim_context_idx = id - HIT_SIM_BASE;
            } else if (id >= HIT_THEME_BASE && id < HIT_THEME_BASE + 6) {
                const auto& th = all_themes();
                int idx = id - HIT_THEME_BASE;
                if (idx < static_cast<int>(th.size())) {
                    st->cfg.theme_id = th[idx].id;
                    apply_dwm_styling(hwnd, th[idx], false);
                    st->status_banner = "Switched live theme to: " + th[idx].name;
                }
            } else if (id == HIT_TOGGLE_SHIFT) {
                st->preview_shift_held = !st->preview_shift_held;
            } else if (id == HIT_TOGGLE_STRIP) {
                st->cfg.show_icon_strip = !st->cfg.show_icon_strip;
            } else if (id == HIT_TOGGLE_HEADER) {
                st->cfg.show_header_summary = !st->cfg.show_header_summary;
            } else if (id == HIT_TOGGLE_FILTER) {
                st->cfg.enable_type_to_filter = !st->cfg.enable_type_to_filter;
            } else if (id == HIT_TOGGLE_COMPACT) {
                st->cfg.compact_density = !st->cfg.compact_density;
                st->status_banner = st->cfg.compact_density ? "Enabled Compact / Classic XP Density Mode" : "Switched to Standard Density";
            } else if (id == HIT_TOGGLE_BADGES) {
                st->cfg.show_latency_badges = !st->cfg.show_latency_badges;
            } else if (id == HIT_UX_AUTOCOPY) {
                st->cfg.auto_copy_on_highlight = !st->cfg.auto_copy_on_highlight;
                st->status_banner = st->cfg.auto_copy_on_highlight
                                        ? "Auto-Copy File Path on Highlight: ENABLED (with Smart Clipboard Guard)"
                                        : "Auto-Copy File Path on Highlight: DISABLED";
            } else if (id == HIT_UX_CLIPGUARD) {
                st->cfg.auto_copy_preserve_non_paths = !st->cfg.auto_copy_preserve_non_paths;
                st->status_banner = st->cfg.auto_copy_preserve_non_paths
                                        ? "Smart Clipboard Guard ON: non-path clipboard text is protected"
                                        : "Smart Clipboard Guard OFF: highlight always copies path";
            } else if (id == HIT_UX_HDRCOPY) {
                st->cfg.click_header_copies_path = !st->cfg.click_header_copies_path;
            } else if (id == HIT_UX_MIDSHIFT) {
                st->cfg.middle_click_runs_shift_verb = !st->cfg.middle_click_runs_shift_verb;
            } else if (id == HIT_UX_HOVERSUB) {
                st->cfg.hover_opens_submenus = !st->cfg.hover_opens_submenus;
            } else if (id == HIT_UX_EDGEFLIP) {
                st->cfg.smart_edge_flip = !st->cfg.smart_edge_flip;
            } else if (id == HIT_UX_WOW64) {
                st->cfg.enable_wow64_32bit_bridge = !st->cfg.enable_wow64_32bit_bridge;
                st->status_banner = st->cfg.enable_wow64_32bit_bridge
                                        ? "WoW64 32-Bit Hook Bridge enabled for x86 apps on 64-bit Windows"
                                        : "WoW64 32-Bit Hook Bridge disabled";
            } else if (id == HIT_UX_DWELL) {
                static const uint32_t kDwells[4] = {0, 150, 250, 500};
                int next = 0;
                for (int i = 0; i < 4; ++i) {
                    if (st->cfg.auto_copy_dwell_ms == kDwells[i]) { next = (i + 1) % 4; break; }
                }
                st->cfg.auto_copy_dwell_ms = kDwells[next];
                st->status_banner = "Auto-Copy highlight dwell set to " + std::to_string(st->cfg.auto_copy_dwell_ms) + " ms";
            } else if (id >= HIT_COPYFMT_BASE && id < HIT_COPYFMT_BASE + 4) {
                st->cfg.auto_copy_format = static_cast<AutoCopyFormat>(id - HIT_COPYFMT_BASE);
                st->status_banner = std::string("Auto-Copy path format: ") + auto_copy_format_label(st->cfg.auto_copy_format);
            } else if (id == HIT_BTN_WIN11_UNIF) {
                st->cfg.unified_win11_menu = !st->cfg.unified_win11_menu;
                set_win11_unified_classic_mode(st->cfg.unified_win11_menu);
                st->status_banner = st->cfg.unified_win11_menu
                                        ? "Enabled Win11 Unified Single-Tier Menu (CLSID override applied)"
                                        : "Restored default Win11 two-tier menu";
            } else if (id >= HIT_SCOPE_BASE && id < HIT_SCOPE_BASE + 5) {
                unsigned int flags[5] = {SC_SCOPE_LOCAL_SHELL, SC_SCOPE_EXPLORER, SC_SCOPE_FILE_DIALOGS, SC_SCOPE_THIRD_PARTY_FM, SC_SCOPE_ALL_SHELL_MENUS};
                st->cfg.hook_scope ^= flags[id - HIT_SCOPE_BASE];
                st->status_banner = "Updated Local Shell & Hook scope mask: " + std::to_string(st->cfg.hook_scope);
            } else if (id == HIT_BTN_SAVE_CFG) {
                bool ok = !st->config_path.empty() && st->cfg.save_to_file(st->config_path);
                st->status_banner = ok ? ("Saved configuration to " + st->config_path) : "Failed to save configuration";
            } else if (id == HIT_BTN_TEST_POPUP) {
                POINT scr = pt;
                ClientToScreen(hwnd, &scr);
                MenuModel model = build_simulated_menu_model(*st);
                auto res = show_interactive_popup(hwnd, model, st->cfg, scr.x - 160, scr.y + 12);
                if (res.accepted) {
                    auto act = execute_menu_item(hwnd, res.chosen_item, model.context, res.shift_held);
                    st->status_banner = "Invoked [" + res.chosen_item.label + "]: " + act.message;
                }
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

int run_studio_gui(StudioAppState& st) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = StudioWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"StarContextStudioWndV1";
    RegisterClassExW(&wc);

    RECT wr = {0, 0, 1280, 800};
    AdjustWindowRect(&wr, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName,
        L"StarContext Studio v" STARCONTEXT_VERSION_WSTR L" — Unified Context Menu & Local Shell Replacement",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT,
        wr.right - wr.left, wr.bottom - wr.top,
        nullptr, nullptr, wc.hInstance, &st);

    if (!hwnd) return 1;
    apply_dwm_styling(hwnd, resolve_theme(st.cfg.theme_id), false);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

} // namespace starctx
