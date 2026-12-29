#pragma once
#include "menu_model.h"
#include "version.h"
#include <string>
#include <vector>

namespace starctx {

struct CustomActionRule {
    std::string id;
    std::string label;
    std::string shift_label;
    std::string icon_glyph;
    std::string command;
    std::string shift_command;
    std::string extensions = "*";       // e.g. "*.mp4;*.mkv" or "*"
    std::string context_filter = "any"; // "any", "file", "folder", "background", "desktop", "git"
    int min_count = 0;
    int max_count = 0;                  // 0 = unlimited
    bool require_git_repo = false;
    bool run_elevated = false;
    bool hidden_console = false;
    bool enabled = true;
};

struct ExtensionTameRule {
    std::string pattern;                // Extension name or CLSID substring (case-insensitive)
    ExtensionPolicy policy = ExtensionPolicy::Allow;
    std::string submenu_name = "More Tools";
    uint32_t max_latency_ms = 120;
};

enum class AutoCopyFormat {
    WindowsPath = 0,
    QuotedPath  = 1,
    PosixPath   = 2,
    FilenameOnly = 3,
};

struct Config {
    std::string theme_id = "win11-mica-dark";
    unsigned int hook_scope = SC_SCOPE_DEFAULT;
    uint32_t extension_timeout_ms = 120;
    int max_selection_verbs_limit = 500; // Bypass Windows' 15-file limit
    bool unified_win11_menu = true;      // Merge Win11 + legacy without "Show more options"
    bool show_icon_strip = true;
    bool show_header_summary = true;
    bool show_latency_badges = true;
    bool enable_type_to_filter = true;
    bool enable_shift_morph = true;
    bool compact_density = false;
    bool bypass_with_ctrl_alt = true;

    // UX Tweaks (v0.2.0)
    bool auto_copy_on_highlight = false;         // Auto-copy highlighted file path in Explorer / Local Shell & popup
    AutoCopyFormat auto_copy_format = AutoCopyFormat::WindowsPath;
    uint32_t auto_copy_dwell_ms = 250;           // Debounce dwell before auto-copying highlighted selection
    bool auto_copy_preserve_non_paths = true;    // Smart Clipboard Guard: don't clobber non-path clipboard text
    bool click_header_copies_path = true;        // Click popup summary header to copy path (Shift+Click: filename)
    bool middle_click_runs_shift_verb = true;    // Middle-click any item to trigger its Shift/elevated alternate verb
    bool hover_opens_submenus = true;            // Open submenus smoothly on hover
    uint32_t hover_submenu_ms = 160;
    bool smart_edge_flip = true;                 // Flip icon strip to bottom when spawning near lower screen edge
    bool enable_wow64_32bit_bridge = true;       // On 64-bit Windows, also attach 32-bit hook worker for WoW64 apps

    // Local shell & process targeting (works with StarDesktop, ModernShell, Cairo, file managers, Open/Save dialogs)
    std::vector<std::string> shell_allowlist = {
        "explorer.exe",
        "stardesktop.exe",
        "modernshell.exe",
        "cairodesktop.exe",
        "dopus.exe",
        "totalcmd.exe",
        "totalcmd64.exe",
        "onecommander.exe",
        "xyplorer.exe",
        "freecommander.exe",
        "files.exe",
        "doublecmd.exe",
        "altap salamander.exe",
        "q-dir.exe",
        "starcontext.exe",
        "starcontext-x86.exe",
        "starcontext-xp.exe",
    };

    // Never inject into anti-cheat / fullscreen games or protected system processes
    std::vector<std::string> process_denylist = {
        "csrss.exe",
        "lsass.exe",
        "winlogon.exe",
        "dwm.exe",
        "smss.exe",
        "services.exe",
        "svchost.exe",
        "easyanticheat.exe",
        "beservice.exe",
        "vgtray.exe",
    };

    std::vector<CustomActionRule> custom_actions;
    std::vector<ExtensionTameRule> tame_rules;

    static Config make_default();
    bool is_process_eligible(const std::string& process_exe,
                             const std::string& active_local_shell,
                             bool has_shell_dialog_window = false) const;
    bool matches_custom_rule(const CustomActionRule& rule, const SelectionContext& ctx) const;
    ExtensionPolicy resolve_extension_policy(const std::string& ext_name,
                                             uint32_t measured_ms,
                                             std::string* out_submenu = nullptr) const;
    void apply_rules_and_merge(MenuModel& model, const std::vector<MenuItem>& native_items) const;

    std::string serialize_ini() const;
    bool load_from_ini_text(const std::string& text);
    bool save_to_file(const std::string& path) const;
    bool load_from_file(const std::string& path);
};

std::string format_auto_copy_paths(const SelectionContext& ctx, AutoCopyFormat fmt);
bool looks_like_filesystem_path(const std::string& text);
const char* auto_copy_format_label(AutoCopyFormat fmt);

} // namespace starctx
