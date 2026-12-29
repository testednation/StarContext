#pragma once
#include "../common/menu_model.h"
#include <windows.h>
#include <string>

namespace starctx {

struct ActionResult {
    bool ok = false;
    std::string message;
};

bool copy_utf8_to_clipboard(HWND owner, const std::string& text);
ActionResult execute_menu_item(HWND owner, const MenuItem& item, const SelectionContext& ctx, bool shift_held);

} // namespace starctx
