#include "config.h"
#include <algorithm>
#include <fstream>
#include <sstream>

namespace starctx {

Config Config::make_default() {
    Config c;
    c.custom_actions = {
        {
            "custom.terminal",
            "Open in Terminal",
            "Open Admin Terminal",
            "TERM",
            "builtin:terminal",
            "builtin:terminal_admin",
            "*",
            "any",
            0, 0, false, false, false, true
        },
        {
            "custom.copy_path",
            "Copy Full Path",
            "Copy POSIX / WSL Path",
            "PATH",
            "builtin:copy_path",
            "builtin:copy_path_posix",
            "*",
            "any",
            0, 0, false, false, false, true
        },
        {
            "custom.hash",
            "Copy SHA-256 Checksum",
            "Copy MD5 Checksum",
            "HASH",
            "builtin:hash_sha256",
            "builtin:hash_md5",
            "*",
            "file",
            1, 1, false, false, false, true
        },
        {
            "custom.unblock",
            "Unblock Downloaded File",
            "Inspect Alternate Data Streams",
            "SHIELD",
            "builtin:unblock",
            "builtin:inspect_ads",
            "*.exe;*.msi;*.zip;*.7z;*.rar;*.ps1;*.bat;*.cmd;*.dll;*.pdf;*.iso",
            "file",
            1, 0, false, false, false, true
        },
        {
            "custom.git_status",
            "Git Status (Repo)",
            "Git Diff Summary",
            "GIT",
            "cmd.exe /k git -C \"{dir}\" status",
            "cmd.exe /k git -C \"{dir}\" diff --stat",
            "*",
            "git",
            0, 0, true, false, false, true
        }
    };

    c.tame_rules = {
        {"Give access to", ExtensionPolicy::MoveToSubmenu, "System & Sharing", 120},
        {"Restore previous versions", ExtensionPolicy::MoveToSubmenu, "System & Sharing", 120},
        {"Include in library", ExtensionPolicy::Hide, "", 120},
        {"Pin to Quick access", ExtensionPolicy::MoveToSubmenu, "Navigation", 120},
        {"OneDrive", ExtensionPolicy::Quarantine, "Cloud Sync", 100},
        {"Dropbox", ExtensionPolicy::Quarantine, "Cloud Sync", 100},
    };
    return c;
}

static std::string base_exe_lower(const std::string& p) {
    size_t slash = p.find_last_of("\\/");
    std::string leaf = (slash == std::string::npos) ? p : p.substr(slash + 1);
    return to_lower_ascii(leaf);
}

bool Config::is_process_eligible(const std::string& process_exe,
                                 const std::string& active_local_shell,
                                 bool has_shell_dialog_window) const {
    std::string exe = base_exe_lower(process_exe);
    if (exe.empty()) return false;

    for (const auto& denied : process_denylist) {
        if (to_lower_ascii(denied) == exe) return false;
    }

    if ((hook_scope & SC_SCOPE_ALL_SHELL_MENUS) != 0) {
        return true;
    }

    if ((hook_scope & SC_SCOPE_EXPLORER) != 0 && exe == "explorer.exe") {
        return true;
    }

    // Match the dynamically detected local Windows shell (e.g., StarDesktop.exe, ModernShell.exe, Cairo, custom Winlogon\Shell)
    if ((hook_scope & SC_SCOPE_LOCAL_SHELL) != 0 && !active_local_shell.empty()) {
        if (exe == base_exe_lower(active_local_shell)) {
            return true;
        }
    }

    // Match open/save common file dialogs (IFileDialog / GetOpenFileName hosting SHELLDLL_DefView)
    if ((hook_scope & SC_SCOPE_FILE_DIALOGS) != 0 && has_shell_dialog_window) {
        return true;
    }

    if ((hook_scope & SC_SCOPE_THIRD_PARTY_FM) != 0 || (hook_scope & SC_SCOPE_LOCAL_SHELL) != 0) {
        for (const auto& allowed : shell_allowlist) {
            if (to_lower_ascii(allowed) == exe) {
                if (exe == "explorer.exe" && (hook_scope & SC_SCOPE_EXPLORER) == 0) {
                    continue;
                }
                return true;
            }
        }
    }

    return false;
}

bool Config::matches_custom_rule(const CustomActionRule& rule, const SelectionContext& ctx) const {
    if (!rule.enabled) return false;
    if (rule.require_git_repo && !ctx.is_git_repo) return false;

    int count = static_cast<int>(ctx.paths.size());
    if (rule.min_count > 0 && count < rule.min_count) return false;
    if (rule.max_count > 0 && count > rule.max_count) return false;

    std::string cf = to_lower_ascii(rule.context_filter);
    if (cf == "file") {
        if (ctx.kind != ContextKind::File && ctx.kind != ContextKind::MultiFile) return false;
    } else if (cf == "folder") {
        if (ctx.kind != ContextKind::Folder) return false;
    } else if (cf == "background") {
        if (ctx.kind != ContextKind::Background && ctx.kind != ContextKind::Desktop) return false;
    } else if (cf == "desktop") {
        if (ctx.kind != ContextKind::Desktop) return false;
    } else if (cf == "git") {
        if (!ctx.is_git_repo) return false;
    }

    if (!rule.extensions.empty() && rule.extensions != "*" && rule.extensions != "*.*") {
        if (ctx.paths.empty()) return false;
        bool any_match = false;
        for (const auto& p : ctx.paths) {
            if (glob_match_ci(rule.extensions, p)) {
                any_match = true;
                break;
            }
        }
        if (!any_match) return false;
    }
    return true;
}

ExtensionPolicy Config::resolve_extension_policy(const std::string& ext_name,
                                                 uint32_t measured_ms,
                                                 std::string* out_submenu) const {
    std::string lower = to_lower_ascii(ext_name);
    for (const auto& r : tame_rules) {
        std::string pat = to_lower_ascii(r.pattern);
        if (!pat.empty() && lower.find(pat) != std::string::npos) {
            if (out_submenu) *out_submenu = r.submenu_name;
            return r.policy;
        }
    }
    if (measured_ms > extension_timeout_ms) {
        if (out_submenu) *out_submenu = "Slow Extensions";
        return ExtensionPolicy::Quarantine;
    }
    return ExtensionPolicy::Allow;
}

void Config::apply_rules_and_merge(MenuModel& model, const std::vector<MenuItem>& native_items) const {
    model.pinned_actions.clear();
    model.items.clear();
    model.merged_win11_unified = unified_win11_menu;

    // 1. Default customizable quick-action icon strip
    if (show_icon_strip) {
        auto add_pin = [&](uint32_t id, const char* key, const char* lbl, const char* shift_lbl,
                           const char* glyph, const char* cmd, const char* shift_cmd, const char* sc) {
            MenuItem mi;
            mi.id = id;
            mi.key = key;
            mi.label = lbl;
            mi.shift_label = shift_lbl;
            mi.icon_glyph = glyph;
            mi.command = cmd;
            mi.shift_command = shift_cmd;
            mi.shortcut = sc;
            mi.kind = ActionKind::Builtin;
            mi.pinned_strip = true;
            model.pinned_actions.push_back(std::move(mi));
        };
        add_pin(9001, "pin.cut",   "Cut",    "Cut",    "CUT",  "builtin:cut",        "builtin:copy_path",       "Ctrl+X");
        add_pin(9002, "pin.copy",  "Copy",   "Copy",   "COPY", "builtin:copy",       "builtin:copy_path",       "Ctrl+C");
        add_pin(9003, "pin.paste", "Paste",  "Link",   "PST",  "builtin:paste",      "builtin:paste_symlink",   "Ctrl+V");
        add_pin(9004, "pin.ren",   "Rename", "Batch",  "REN",  "builtin:rename",     "builtin:rename",          "F2");
        add_pin(9005, "pin.path",  "Path",   "POSIX",  "PATH", "builtin:copy_path",  "builtin:copy_path_posix", "Ctrl+Shift+C");
        add_pin(9006, "pin.del",   "Delete", "Shred",  "DEL",  "builtin:delete",     "builtin:delete_perm",     "Del");
        add_pin(9007, "pin.props", "Props",  "Hash",   "PROP", "builtin:properties", "builtin:hash_sha256",     "Alt+Enter");
    }

    // 2. Merge native items while applying Hide / MoveToSubmenu / Quarantine policies
    std::vector<MenuItem> submenus;
    auto find_or_create_submenu = [&](const std::string& title) -> MenuItem& {
        for (auto& sm : submenus) {
            if (sm.label == title) return sm;
        }
        MenuItem sm;
        sm.id = 8000u + static_cast<uint32_t>(submenus.size());
        sm.key = "submenu." + to_lower_ascii(title);
        sm.label = title;
        sm.icon_glyph = "DIR";
        sm.kind = ActionKind::Submenu;
        submenus.push_back(std::move(sm));
        return submenus.back();
    };

    for (const auto& raw : native_items) {
        if (raw.kind == ActionKind::Separator) {
            if (!model.items.empty() && model.items.back().kind != ActionKind::Separator) {
                model.items.push_back(raw);
            }
            continue;
        }

        // Strip Win11's redundant "Show more options" since everything is unified!
        std::string low_label = to_lower_ascii(raw.label);
        if (unified_win11_menu && low_label.find("show more options") != std::string::npos) {
            continue;
        }

        std::string target_sub;
        std::string check_name = !raw.source_extension.empty() ? (raw.source_extension + " " + raw.label) : raw.label;
        ExtensionPolicy pol = resolve_extension_policy(check_name, raw.latency_ms, &target_sub);

        if (pol == ExtensionPolicy::Hide) {
            continue;
        } else if (pol == ExtensionPolicy::MoveToSubmenu || pol == ExtensionPolicy::Quarantine) {
            std::string sub_name = target_sub.empty() ? "More Tools" : target_sub;
            find_or_create_submenu(sub_name).children.push_back(raw);
        } else {
            model.items.push_back(raw);
        }
    }

    // 3. Append matching custom/builtin StarContext power actions
    bool added_custom_sep = false;
    uint32_t next_custom_id = 9500;
    for (const auto& rule : custom_actions) {
        if (!matches_custom_rule(rule, model.context)) continue;
        if (!added_custom_sep && !model.items.empty() && model.items.back().kind != ActionKind::Separator) {
            MenuItem sep;
            sep.kind = ActionKind::Separator;
            model.items.push_back(std::move(sep));
            added_custom_sep = true;
        }
        MenuItem mi;
        mi.id = next_custom_id++;
        mi.key = rule.id;
        mi.label = rule.label;
        mi.shift_label = rule.shift_label;
        mi.icon_glyph = rule.icon_glyph;
        mi.command = rule.command;
        mi.shift_command = rule.shift_command;
        mi.kind = (rule.command.rfind("builtin:", 0) == 0) ? ActionKind::Builtin : ActionKind::CustomCommand;
        mi.run_elevated = rule.run_elevated;
        mi.hidden_console = rule.hidden_console;
        model.items.push_back(std::move(mi));
    }

    // 4. Append auto-grouped submenus at the bottom
    if (!submenus.empty()) {
        if (!model.items.empty() && model.items.back().kind != ActionKind::Separator) {
            MenuItem sep;
            sep.kind = ActionKind::Separator;
            model.items.push_back(std::move(sep));
        }
        for (auto& sm : submenus) {
            model.items.push_back(std::move(sm));
        }
    }
}

std::string format_auto_copy_paths(const SelectionContext& ctx, AutoCopyFormat fmt) {
    std::vector<std::string> targets = ctx.paths;
    if (targets.empty() && !ctx.directory.empty()) {
        targets.push_back(ctx.directory);
    }
    if (targets.empty()) return {};

    auto format_one = [&](const std::string& p) -> std::string {
        switch (fmt) {
        case AutoCopyFormat::QuotedPath:
            return "\"" + p + "\"";
        case AutoCopyFormat::PosixPath: {
            SelectionContext tmp;
            tmp.paths = {p};
            return expand_template("{posix_path}", tmp);
        }
        case AutoCopyFormat::FilenameOnly: {
            size_t slash = p.find_last_of("\\/");
            return (slash == std::string::npos) ? p : p.substr(slash + 1);
        }
        case AutoCopyFormat::WindowsPath:
        default:
            return p;
        }
    };

    std::string out;
    for (size_t i = 0; i < targets.size(); ++i) {
        if (i > 0) out += "\r\n";
        out += format_one(targets[i]);
    }
    return out;
}

bool looks_like_filesystem_path(const std::string& text) {
    if (text.empty()) return true; // Empty clipboard is safe to populate
    // Trim leading whitespace and optional surrounding quotes
    size_t start = 0;
    while (start < text.size() && (text[start] == ' ' || text[start] == '\t' || text[start] == '\r' || text[start] == '\n')) ++start;
    if (start >= text.size()) return true;
    size_t end = text.find_first_of("\r\n", start);
    std::string first = (end == std::string::npos) ? text.substr(start) : text.substr(start, end - start);
    if (first.size() >= 2 && first.front() == '"' && first.back() == '"') {
        first = first.substr(1, first.size() - 2);
    }
    // Windows drive path: C:\... or C:/...
    if (first.size() >= 3 && std::isalpha(static_cast<unsigned char>(first[0])) && first[1] == ':' &&
        (first[2] == '\\' || first[2] == '/')) {
        return true;
    }
    // UNC network share: \\server\share
    if (first.size() >= 4 && first[0] == '\\' && first[1] == '\\') return true;
    // POSIX / WSL path: /mnt/c/... or /home/...
    if (first.size() >= 2 && first[0] == '/') return true;
    return false;
}

const char* auto_copy_format_label(AutoCopyFormat fmt) {
    switch (fmt) {
    case AutoCopyFormat::QuotedPath:   return "Quoted Path";
    case AutoCopyFormat::PosixPath:    return "POSIX / WSL";
    case AutoCopyFormat::FilenameOnly: return "Filename Only";
    case AutoCopyFormat::WindowsPath:
    default:                           return "Windows Path";
    }
}

std::string Config::serialize_ini() const {
    std::ostringstream oss;
    oss << "[general]\n";
    oss << "theme=" << theme_id << "\n";
    oss << "hook_scope=" << hook_scope << "\n";
    oss << "extension_timeout_ms=" << extension_timeout_ms << "\n";
    oss << "max_selection_verbs_limit=" << max_selection_verbs_limit << "\n";
    oss << "unified_win11_menu=" << (unified_win11_menu ? 1 : 0) << "\n";
    oss << "show_icon_strip=" << (show_icon_strip ? 1 : 0) << "\n";
    oss << "show_header_summary=" << (show_header_summary ? 1 : 0) << "\n";
    oss << "show_latency_badges=" << (show_latency_badges ? 1 : 0) << "\n";
    oss << "enable_type_to_filter=" << (enable_type_to_filter ? 1 : 0) << "\n";
    oss << "enable_shift_morph=" << (enable_shift_morph ? 1 : 0) << "\n";
    oss << "compact_density=" << (compact_density ? 1 : 0) << "\n";
    oss << "bypass_with_ctrl_alt=" << (bypass_with_ctrl_alt ? 1 : 0) << "\n\n";

    oss << "[ux_tweaks]\n";
    oss << "auto_copy_on_highlight=" << (auto_copy_on_highlight ? 1 : 0) << "\n";
    oss << "auto_copy_format=" << static_cast<int>(auto_copy_format) << "\n";
    oss << "auto_copy_dwell_ms=" << auto_copy_dwell_ms << "\n";
    oss << "auto_copy_preserve_non_paths=" << (auto_copy_preserve_non_paths ? 1 : 0) << "\n";
    oss << "click_header_copies_path=" << (click_header_copies_path ? 1 : 0) << "\n";
    oss << "middle_click_runs_shift_verb=" << (middle_click_runs_shift_verb ? 1 : 0) << "\n";
    oss << "hover_opens_submenus=" << (hover_opens_submenus ? 1 : 0) << "\n";
    oss << "hover_submenu_ms=" << hover_submenu_ms << "\n";
    oss << "smart_edge_flip=" << (smart_edge_flip ? 1 : 0) << "\n";
    oss << "enable_wow64_32bit_bridge=" << (enable_wow64_32bit_bridge ? 1 : 0) << "\n\n";

    oss << "[shell_allowlist]\n";
    for (const auto& s : shell_allowlist) oss << "proc=" << s << "\n";
    oss << "\n[process_denylist]\n";
    for (const auto& s : process_denylist) oss << "proc=" << s << "\n";

    oss << "\n[tame_rules]\n";
    for (const auto& r : tame_rules) {
        oss << "rule=" << r.pattern << "|" << static_cast<int>(r.policy) << "|" << r.submenu_name << "|" << r.max_latency_ms << "\n";
    }
    return oss.str();
}

bool Config::load_from_ini_text(const std::string& text) {
    std::istringstream iss(text);
    std::string line, section;
    bool cleared_allow = false, cleared_deny = false, cleared_tame = false;

    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);

        if (section == "general") {
            if (k == "theme") theme_id = v;
            else if (k == "hook_scope") hook_scope = static_cast<unsigned int>(std::stoul(v));
            else if (k == "extension_timeout_ms") extension_timeout_ms = static_cast<uint32_t>(std::stoul(v));
            else if (k == "max_selection_verbs_limit") max_selection_verbs_limit = std::stoi(v);
            else if (k == "unified_win11_menu") unified_win11_menu = (v == "1" || v == "true");
            else if (k == "show_icon_strip") show_icon_strip = (v == "1" || v == "true");
            else if (k == "show_header_summary") show_header_summary = (v == "1" || v == "true");
            else if (k == "show_latency_badges") show_latency_badges = (v == "1" || v == "true");
            else if (k == "enable_type_to_filter") enable_type_to_filter = (v == "1" || v == "true");
            else if (k == "enable_shift_morph") enable_shift_morph = (v == "1" || v == "true");
            else if (k == "compact_density") compact_density = (v == "1" || v == "true");
            else if (k == "bypass_with_ctrl_alt") bypass_with_ctrl_alt = (v == "1" || v == "true");
        } else if (section == "ux_tweaks") {
            if (k == "auto_copy_on_highlight") auto_copy_on_highlight = (v == "1" || v == "true");
            else if (k == "auto_copy_format") {
                int fv = std::stoi(v);
                if (fv >= 0 && fv <= 3) auto_copy_format = static_cast<AutoCopyFormat>(fv);
            }
            else if (k == "auto_copy_dwell_ms") auto_copy_dwell_ms = static_cast<uint32_t>(std::stoul(v));
            else if (k == "auto_copy_preserve_non_paths") auto_copy_preserve_non_paths = (v == "1" || v == "true");
            else if (k == "click_header_copies_path") click_header_copies_path = (v == "1" || v == "true");
            else if (k == "middle_click_runs_shift_verb") middle_click_runs_shift_verb = (v == "1" || v == "true");
            else if (k == "hover_opens_submenus") hover_opens_submenus = (v == "1" || v == "true");
            else if (k == "hover_submenu_ms") hover_submenu_ms = static_cast<uint32_t>(std::stoul(v));
            else if (k == "smart_edge_flip") smart_edge_flip = (v == "1" || v == "true");
            else if (k == "enable_wow64_32bit_bridge") enable_wow64_32bit_bridge = (v == "1" || v == "true");
        } else if (section == "shell_allowlist" && k == "proc") {
            if (!cleared_allow) { shell_allowlist.clear(); cleared_allow = true; }
            shell_allowlist.push_back(v);
        } else if (section == "process_denylist" && k == "proc") {
            if (!cleared_deny) { process_denylist.clear(); cleared_deny = true; }
            process_denylist.push_back(v);
        } else if (section == "tame_rules" && k == "rule") {
            if (!cleared_tame) { tame_rules.clear(); cleared_tame = true; }
            std::vector<std::string> parts;
            size_t start = 0;
            while (start <= v.size()) {
                size_t bar = v.find('|', start);
                parts.push_back(bar == std::string::npos ? v.substr(start) : v.substr(start, bar - start));
                if (bar == std::string::npos) break;
                start = bar + 1;
            }
            if (parts.size() >= 2) {
                ExtensionTameRule r;
                r.pattern = parts[0];
                r.policy = static_cast<ExtensionPolicy>(std::stoi(parts[1]));
                if (parts.size() >= 3) r.submenu_name = parts[2];
                if (parts.size() >= 4) r.max_latency_ms = static_cast<uint32_t>(std::stoul(parts[3]));
                tame_rules.push_back(std::move(r));
            }
        }
    }
    return true;
}

bool Config::save_to_file(const std::string& path) const {
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs << serialize_ini();
    return ofs.good();
}

bool Config::load_from_file(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return false;
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return load_from_ini_text(ss.str());
}

} // namespace starctx
