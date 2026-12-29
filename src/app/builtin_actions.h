#pragma once
#include "../common/config.h"
#include "../common/menu_model.h"
#include <windows.h>
#include <string>
#include <vector>

namespace starctx {

struct ActionResult {
    bool ok = false;
    std::string message;
};

bool copy_utf8_to_clipboard(HWND owner, const std::string& text);
bool read_utf8_from_clipboard(HWND owner, std::string& out_text);

// Auto-copy highlighted file path(s) to clipboard respecting Config::auto_copy_format
// and Smart Clipboard Guard (Config::auto_copy_preserve_non_paths).
bool auto_copy_selection_if_allowed(HWND owner, const SelectionContext& ctx, const Config& cfg,
                                    std::string* out_copied = nullptr);

// Queries highlighted/selected file paths from the active foreground Explorer window
// (via XP-compatible IShellWindows + IShellBrowser + IFolderView) or focused shell view.
bool query_foreground_shell_selection(std::vector<std::string>& out_paths, std::string& out_dir);

ActionResult execute_menu_item(HWND owner, const MenuItem& item, const SelectionContext& ctx, bool shift_held);

} // namespace starctx
