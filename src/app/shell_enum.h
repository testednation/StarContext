#pragma once
#include "../common/menu_model.h"
#include "../common/shell_profiler.h"
#include <windows.h>
#include <string>
#include <vector>

namespace starctx {

struct LocalShellInfo {
    std::string active_shell_exe;       // Owner exe of GetShellWindow()/Progman, or Winlogon\Shell
    std::string winlogon_hkcu_shell;    // HKCU\...\Winlogon\Shell (empty if unset)
    std::string winlogon_hklm_shell;    // HKLM\...\Winlogon\Shell (usually explorer.exe or custom shell)
    uint32_t shell_window_pid = 0;
    bool is_custom_local_shell = false; // True when active shell is not stock explorer.exe
    bool win11_unified_bypass_enabled = false;
    std::vector<std::string> running_shell_hosts; // Explorer, StarDesktop, ModernShell, TotalCmd, DOpus, etc.
};

std::wstring utf8_to_wide(const std::string& s);
std::string wide_to_utf8(const std::wstring& ws);

LocalShellInfo detect_active_local_shell();
void enumerate_registered_extensions(ShellProfiler& profiler);
std::vector<MenuItem> build_native_items_for_paths(const SelectionContext& ctx, uint32_t* out_enum_ms = nullptr);
bool set_win11_unified_classic_mode(bool enable);
bool is_win11_unified_classic_mode_enabled();
bool check_path_in_git_repo(const std::string& path);

} // namespace starctx
