#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace starctx {

enum class ContextKind {
    File,
    MultiFile,
    Folder,
    Background,
    Desktop,
    Drive,
    RecycleBin,
    Taskbar,
    CustomShell,
};

enum class ActionKind {
    NativeMenuId,       // Command ID from intercepted HMENU (IContextMenu / TrackPopupMenuEx)
    ShellVerb,          // ShellExecute / InvokeCommand verb
    ExplorerCommand,    // Windows 11 MSIX / IExplorerCommand
    Builtin,            // Built-in StarContext micro-tool (copy_path, hash_sha256, unblock, etc.)
    CustomCommand,      // User-defined executable/script template with {path}/{dir}/{name}
    Submenu,            // Cascading submenu container
    Separator,          // Visual divider
};

enum class ExtensionPolicy {
    Allow,
    MoveToSubmenu,
    Hide,
    Quarantine,         // Only load asynchronously / defer when latency exceeds budget
};

struct MenuItem {
    uint32_t id = 0;
    std::string key;                // Stable identifier (e.g. "builtin.copy_path", "native.42", "custom.vscode")
    std::string label;              // Display label
    std::string shift_label;        // Optional alternate label when Shift is held (in-place morph!)
    std::string shortcut;           // Right-aligned accelerator hint (e.g. "Ctrl+C", "Shift+Del")
    std::string icon_glyph;         // Crisp icon glyph / symbolic tag (e.g. "CUT", "COPY", "HASH", "TERM")
    std::string command;            // Command template or builtin verb name
    std::string shift_command;      // Alternate command when Shift is held
    std::string source_extension;   // Originating COM/MSIX/shell extension name for latency/taming
    ActionKind kind = ActionKind::NativeMenuId;
    uint32_t native_cmd_id = 0;     // Original HMENU command ID if kind == NativeMenuId
    uint32_t latency_ms = 0;        // Measured handler latency (for slow-extension badge)
    bool enabled = true;
    bool checked = false;
    bool is_default = false;
    bool pinned_strip = false;      // Pinned to top/bottom quick-action icon strip
    bool run_elevated = false;
    bool hidden_console = false;
    std::vector<MenuItem> children; // Non-empty for ActionKind::Submenu
};

struct SelectionContext {
    ContextKind kind = ContextKind::File;
    std::vector<std::string> paths;         // UTF-8 full paths
    std::string directory;                  // Active directory (parent or background dir)
    std::string host_process;               // e.g. "explorer.exe", "StarDesktop.exe", "TotalCmd64.exe", "notepad.exe"
    std::string active_local_shell;         // Detected Winlogon\Shell or GetShellWindow() exe name
    uint32_t host_pid = 0;
    uint64_t total_bytes = 0;
    bool shift_held = false;
    bool ctrl_held = false;
    bool alt_held = false;
    bool is_git_repo = false;
    bool is_elevated = false;
    int anchor_x = 0;
    int anchor_y = 0;

    std::string summary_header() const;
    std::string primary_extension() const; // lowercase without dot, e.g. "png"
};

struct MenuModel {
    SelectionContext context;
    std::vector<MenuItem> pinned_actions;   // Quick-action icon strip
    std::vector<MenuItem> items;            // Main unified menu items
    uint32_t total_enum_ms = 0;
    bool merged_win11_unified = true;
};

// Fuzzy filter helper for instant type-to-search inside the popup menu
struct FilterMatch {
    int item_index = -1;
    int child_index = -1; // -1 if top-level match
    int score = 0;
};

std::string to_lower_ascii(std::string s);
std::string format_bytes(uint64_t bytes);
std::string expand_template(const std::string& tmpl, const SelectionContext& ctx);
bool glob_match_ci(const std::string& pattern_list, const std::string& filename);
int fuzzy_score(const std::string& query, const std::string& candidate);
std::vector<FilterMatch> filter_menu_items(const std::vector<MenuItem>& items, const std::string& query);

} // namespace starctx
