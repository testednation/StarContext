#pragma once
#include "../common/config.h"
#include "../common/shell_profiler.h"
#include "shell_enum.h"
#include <windows.h>
#include <string>

namespace starctx {

enum class StudioTab {
    MenuDesigner = 0,
    ExtensionProfiler = 1,
    LocalShellHooks = 2,
    UxTweaksAndXp = 3,
};

struct StudioAppState {
    Config cfg;
    LocalShellInfo shell_info;
    ShellProfiler profiler;
    StudioTab active_tab = StudioTab::MenuDesigner;
    int sim_context_idx = 0; // 0: Single File, 1: Multi-Select (24), 2: Folder BG, 3: Local Shell Desktop, 4: Git Repo
    bool preview_shift_held = false;
    bool hook_running = true;
    std::string preview_filter;
    std::string status_banner = "Ready  -  Unified menu active across Explorer, Local Shell & File Dialogs";
    std::string config_path;
};

MenuModel build_simulated_menu_model(const StudioAppState& st);
void populate_demo_profiler_if_sparse(ShellProfiler& profiler);

void draw_studio_surface(HDC hdc, int width, int height, const StudioAppState& st);
bool render_studio_screenshot_bmp(const std::string& out_bmp_path, const StudioAppState& st, int width = 1280, int height = 800);
int run_studio_gui(StudioAppState& st);

} // namespace starctx
