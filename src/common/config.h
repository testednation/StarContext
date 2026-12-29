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

} // namespace starctx
