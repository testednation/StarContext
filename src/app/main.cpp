#include "../common/version.h"
#include "../common/config.h"
#include "../common/hash.h"
#include "../common/ipc_protocol.h"
#include "../common/shell_profiler.h"
#include "shell_enum.h"
#include "builtin_actions.h"
#include "popup_window.h"
#include "studio_window.h"
#include "themes.h"

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

using InstallHook_t   = BOOL(__stdcall*)(unsigned int);
using UninstallHook_t = BOOL(__stdcall*)(void);

std::string get_default_config_path() {
    wchar_t buf[MAX_PATH * 2]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    std::wstring dir = (n > 0) ? std::wstring(buf, n) : L".\\StarContext.exe";
    size_t slash = dir.find_last_of(L"\\/");
    if (slash != std::wstring::npos) dir.resize(slash);
    else dir = L".";
    return starctx::wide_to_utf8(dir + L"\\starcontext.ini");
}

void print_usage() {
    std::printf(
        "StarContext v%s (%s) - Drop-In Context Menu Replacement for Windows & Local Shells\n"
        "Usage:\n"
        "  StarContext.exe                                  Launch Visual Studio Configurator\n"
        "  StarContext.exe --show <path1> [path2...]        Pop up unified menu from any local shell/CLI\n"
        "  StarContext.exe --background <dir>               Pop up folder/desktop background menu\n"
        "  StarContext.exe --at <x>,<y>                     Anchor popup at screen coordinates\n"
        "  StarContext.exe --daemon [--scope=<mode>]        Run resident IPC + local-shell hook daemon\n"
        "                                                   Modes: default | local-shell | explorer | all\n"
        "  StarContext.exe --detect-shell                   Inspect active local shell & running hosts\n"
        "  StarContext.exe --audit                          Audit registered shell extensions & latency\n"
        "  StarContext.exe --win11-unified on|off           Toggle Win11 single-tier unified menu override\n"
        "  StarContext.exe --theme=<id>                     Select theme (win11-mica-dark, win11-mica-light,\n"
        "                                                   starcontext-obsidian, nord-frost, classic-compact, high-contrast)\n"
        "  StarContext.exe --shot <out.bmp> [--tab=0|1|2]   Render 1280x800 showcase screenshot BMP\n"
        "  StarContext.exe --self-test                      Run built-in verification self-tests\n",
        STARCONTEXT_VERSION_STR, STARCONTEXT_PUBLISHER);
}

int run_ipc_daemon(const starctx::Config& cfg, bool keep_console) {
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, STARCONTEXT_MUTEX_NAME);
    if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        std::printf("[StarContext] Daemon already running.\n");
        CloseHandle(hMutex);
        return 0;
    }

    if (!keep_console) {
        HWND cw = GetConsoleWindow();
        if (cw) ShowWindow(cw, SW_HIDE);
        FreeConsole();
    }

    // Load companion StarContextHook DLL (matching architecture)
#ifdef _WIN64
    const wchar_t* hookDll = L"StarContextHook64.dll";
#else
    const wchar_t* hookDll = L"StarContextHook32.dll";
#endif
    HMODULE hHook = LoadLibraryW(hookDll);
    if (!hHook) hHook = LoadLibraryW(L"StarContextHookXP.dll");

    InstallHook_t fnInstall = hHook ? reinterpret_cast<InstallHook_t>(GetProcAddress(hHook, "StarContext_InstallHook")) : nullptr;
    UninstallHook_t fnUninstall = hHook ? reinterpret_cast<UninstallHook_t>(GetProcAddress(hHook, "StarContext_UninstallHook")) : nullptr;

    if (fnInstall) {
        fnInstall(cfg.hook_scope);
    }

    auto localShell = starctx::detect_active_local_shell();
    HANDLE hShutdown = CreateEventW(nullptr, TRUE, FALSE, STARCONTEXT_EVENT_SHUTDOWN);

    while (WaitForSingleObject(hShutdown, 0) != WAIT_OBJECT_0) {
        HANDLE hPipe = CreateNamedPipeW(
            STARCONTEXT_PIPE_NAME,
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            4, 65536, 65536, 0, nullptr);
        if (hPipe == INVALID_HANDLE_VALUE) {
            Sleep(250);
            continue;
        }

        BOOL connected = ConnectNamedPipe(hPipe, nullptr) ? TRUE : (GetLastError() == ERROR_PIPE_CONNECTED);
        if (connected) {
            std::string payload;
            char buf[4096];
            DWORD got = 0;
            while (ReadFile(hPipe, buf, sizeof(buf), &got, nullptr) && got > 0) {
                payload.append(buf, got);
                if (payload.find("\nEND\n") != std::string::npos || payload.find("END\n") == 0) break;
            }

            starctx::IpcPopupRequest req;
            starctx::IpcPopupResponse res;
            DWORD t0 = GetTickCount();

            if (starctx::deserialize_ipc_request(payload, req)) {
                starctx::MenuModel model;
                model.context.host_pid = req.host_pid;
                model.context.host_process = req.host_process;
                model.context.active_local_shell = localShell.active_shell_exe;
                model.context.directory = req.directory;
                model.context.paths = req.paths;
                model.context.anchor_x = req.x;
                model.context.anchor_y = req.y;
                if (req.flags & 0x00000002u) model.context.kind = starctx::ContextKind::Background;
                else if (req.paths.size() > 1) model.context.kind = starctx::ContextKind::MultiFile;
                else model.context.kind = starctx::ContextKind::File;
                if (!req.directory.empty()) model.context.is_git_repo = starctx::check_path_in_git_repo(req.directory);

                std::vector<starctx::MenuItem> native_items;
                if (!req.menu_items.empty()) {
                    for (const auto& wi : req.menu_items) {
                        starctx::MenuItem mi;
                        mi.id = wi.cmd_id;
                        mi.native_cmd_id = wi.cmd_id;
                        mi.label = wi.label;
                        mi.enabled = wi.enabled;
                        mi.checked = wi.checked;
                        mi.is_default = wi.is_default;
                        mi.kind = wi.is_separator ? starctx::ActionKind::Separator
                                                  : (wi.is_submenu ? starctx::ActionKind::Submenu : starctx::ActionKind::NativeMenuId);
                        mi.icon_glyph = wi.is_submenu ? "DIR" : "APP";
                        if (wi.depth > 0 && !native_items.empty() && native_items.back().kind == starctx::ActionKind::Submenu) {
                            native_items.back().children.push_back(std::move(mi));
                        } else {
                            native_items.push_back(std::move(mi));
                        }
                    }
                } else {
                    native_items = starctx::build_native_items_for_paths(model.context, &model.total_enum_ms);
                }

                cfg.apply_rules_and_merge(model, native_items);
                auto sel = starctx::show_interactive_popup(nullptr, model, cfg, req.x, req.y);
                res.handled = true;
                res.elapsed_ms = static_cast<uint32_t>(GetTickCount() - t0);
                if (sel.accepted) {
                    if (sel.chosen_item.kind == starctx::ActionKind::NativeMenuId && sel.chosen_item.native_cmd_id != 0) {
                        res.invoke_native_id = true;
                        res.selected_cmd_id = sel.chosen_item.native_cmd_id;
                    } else {
                        starctx::execute_menu_item(nullptr, sel.chosen_item, model.context, sel.shift_held);
                    }
                }
            }

            std::string reply = starctx::serialize_ipc_response(res);
            DWORD written = 0;
            WriteFile(hPipe, reply.data(), static_cast<DWORD>(reply.size()), &written, nullptr);
            FlushFileBuffers(hPipe);
            DisconnectNamedPipe(hPipe);
        }
        CloseHandle(hPipe);
    }

    if (fnUninstall) fnUninstall();
    if (hHook) FreeLibrary(hHook);
    if (hShutdown) CloseHandle(hShutdown);
    if (hMutex) CloseHandle(hMutex);
    return 0;
}

int run_self_test() {
    int passed = 0;
    int failed = 0;
    auto check = [&](bool cond, const char* name) {
        if (cond) {
            std::printf("  [PASS] %s\n", name);
            ++passed;
        } else {
            std::printf("  [FAIL] %s\n", name);
            ++failed;
        }
    };

    std::printf("StarContext v%s Runtime Self-Test\n", STARCONTEXT_VERSION_STR);

    // 1. Local shell detection
    auto shell = starctx::detect_active_local_shell();
    check(!shell.active_shell_exe.empty(), "Active local shell detection returns non-empty shell");

    // 2. Process eligibility (works for local shells, not just explorer.exe)
    auto cfg = starctx::Config::make_default();
    check(cfg.is_process_eligible("C:\\Shell\\StarDesktop.exe", "StarDesktop.exe", false),
          "Custom local shell (StarDesktop.exe) eligible under default scope");
    check(cfg.is_process_eligible("C:\\Custom\\MyShell.exe", "MyShell.exe", false),
          "Arbitrary Winlogon\\Shell executable eligible dynamically");
    check(cfg.is_process_eligible("C:\\Windows\\notepad.exe", "explorer.exe", true),
          "Open/Save common file dialog eligible via shell view detection");
    check(!cfg.is_process_eligible("C:\\AntiCheat\\EasyAntiCheat.exe", "explorer.exe", false),
          "Anti-cheat process safely excluded by denylist");

    // 3. SHA-256 & MD5 zero-dep verification
    check(starctx::Sha256::hash_bytes("abc", 3) ==
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "Built-in zero-dep SHA-256 vector matches FIPS 180-4");
    check(starctx::Md5::hash_bytes("abc", 3) == "900150983cd24fb0d6963f7d28e17f72",
          "Built-in zero-dep MD5 vector matches RFC 1321");

    // 4. Unified Win11 menu merge & slow-extension quarantine
    starctx::StudioAppState st;
    st.cfg = cfg;
    st.shell_info = shell;
    starctx::populate_demo_profiler_if_sparse(st.profiler);
    auto model = starctx::build_simulated_menu_model(st);
    check(!model.pinned_actions.empty() && model.items.size() >= 5,
          "Unified menu merger builds pinned icon strip + unified items");

    // 5. Fuzzy type-to-filter search
    auto matches = starctx::filter_menu_items(model.items, "sha");
    check(!matches.empty(), "Type-to-filter fuzzy search finds SHA-256 action");

    // 6. Hook DLL loadable + exports present (if present alongside exe)
#ifdef _WIN64
    HMODULE hHook = LoadLibraryW(L"StarContextHook64.dll");
#else
    HMODULE hHook = LoadLibraryW(L"StarContextHook32.dll");
    if (!hHook) hHook = LoadLibraryW(L"StarContextHookXP.dll");
#endif
    if (hHook) {
        check(GetProcAddress(hHook, "StarContext_ShowForPathsW") != nullptr &&
              GetProcAddress(hHook, "StarContext_TrackPopupMenuEx") != nullptr &&
              GetProcAddress(hHook, "StarContext_InstallHook") != nullptr,
              "StarContextHook DLL exports full Local Shell C SDK");
        FreeLibrary(hHook);
    }

    std::printf("Self-test summary: %d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    starctx::Config cfg = starctx::Config::make_default();
    std::string cfg_path = get_default_config_path();
    cfg.load_from_file(cfg_path);

    bool mode_daemon = false;
    bool mode_show = false;
    bool mode_bg = false;
    bool mode_audit = false;
    bool mode_detect = false;
    bool mode_selftest = false;
    bool keep_console = false;
    bool shift_flag = false;
    std::string shot_path;
    int shot_tab = 0;
    std::string bg_dir;
    std::vector<std::string> show_paths;
    int anchor_x = -1, anchor_y = -1;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h" || arg == "/?") {
            print_usage();
            CoUninitialize();
            return 0;
        } else if (arg == "--version" || arg == "-v") {
            std::printf("StarContext %s\n", STARCONTEXT_VERSION_STR);
            CoUninitialize();
            return 0;
        } else if (arg == "--daemon") {
            mode_daemon = true;
        } else if (arg == "--keep-console") {
            keep_console = true;
        } else if (arg == "--shift") {
            shift_flag = true;
        } else if (arg == "--detect-shell") {
            mode_detect = true;
        } else if (arg == "--audit") {
            mode_audit = true;
        } else if (arg == "--self-test") {
            mode_selftest = true;
        } else if (arg.rfind("--theme=", 0) == 0) {
            cfg.theme_id = arg.substr(8);
        } else if (arg.rfind("--scope=", 0) == 0) {
            std::string sc = starctx::to_lower_ascii(arg.substr(8));
            if (sc == "local-shell") cfg.hook_scope = SC_SCOPE_LOCAL_SHELL | SC_SCOPE_FILE_DIALOGS;
            else if (sc == "explorer") cfg.hook_scope = SC_SCOPE_EXPLORER;
            else if (sc == "all") cfg.hook_scope = SC_SCOPE_DEFAULT | SC_SCOPE_ALL_SHELL_MENUS;
            else cfg.hook_scope = SC_SCOPE_DEFAULT;
        } else if (arg == "--shot" && i + 1 < argc) {
            shot_path = argv[++i];
        } else if (arg.rfind("--tab=", 0) == 0) {
            shot_tab = std::stoi(arg.substr(6));
        } else if (arg == "--at" && i + 1 < argc) {
            std::string xy = argv[++i];
            size_t comma = xy.find(',');
            if (comma != std::string::npos) {
                anchor_x = std::stoi(xy.substr(0, comma));
                anchor_y = std::stoi(xy.substr(comma + 1));
            }
        } else if (arg == "--background" && i + 1 < argc) {
            mode_bg = true;
            bg_dir = argv[++i];
        } else if (arg == "--show") {
            mode_show = true;
            while (i + 1 < argc && argv[i + 1][0] != '-') {
                show_paths.push_back(argv[++i]);
            }
        } else if (arg == "--win11-unified" && i + 1 < argc) {
            std::string v = starctx::to_lower_ascii(argv[++i]);
            bool en = (v == "on" || v == "1" || v == "true");
            bool ok = starctx::set_win11_unified_classic_mode(en);
            std::printf("Win11 unified single-tier override: %s (%s)\n", en ? "ENABLED" : "DISABLED", ok ? "OK" : "FAILED");
            CoUninitialize();
            return ok ? 0 : 1;
        }
    }

    int rc = 0;

    if (mode_selftest) {
        rc = run_self_test();
    } else if (mode_detect) {
        auto info = starctx::detect_active_local_shell();
        std::printf("Active Local Shell : %s (PID %u)\n", info.active_shell_exe.c_str(), info.shell_window_pid);
        std::printf("Custom Local Shell : %s\n", info.is_custom_local_shell ? "YES (non-explorer)" : "NO (explorer.exe)");
        std::printf("HKCU Winlogon Shell: %s\n", info.winlogon_hkcu_shell.empty() ? "(unset)" : info.winlogon_hkcu_shell.c_str());
        std::printf("HKLM Winlogon Shell: %s\n", info.winlogon_hklm_shell.empty() ? "(unset)" : info.winlogon_hklm_shell.c_str());
        std::printf("Win11 Unified Mode : %s\n", info.win11_unified_bypass_enabled ? "ENABLED" : "DEFAULT");
        std::printf("Running Shell Hosts:");
        if (info.running_shell_hosts.empty()) std::printf(" (none detected)");
        for (const auto& h : info.running_shell_hosts) std::printf(" %s", h.c_str());
        std::printf("\n");
    } else if (mode_audit) {
        starctx::ShellProfiler prof;
        starctx::enumerate_registered_extensions(prof);
        std::printf("Registered Shell ContextMenuHandlers: %zu\n", prof.entries().size());
        for (const auto& e : prof.sorted_by_latency()) {
            std::printf("  [%3u ms] %-28s | %-18s | %s\n", e.peak_ms, e.name.c_str(), e.scope.c_str(), e.dll_path.c_str());
        }
    } else if (!shot_path.empty()) {
        starctx::StudioAppState st;
        st.cfg = cfg;
        st.config_path = cfg_path;
        st.shell_info = starctx::detect_active_local_shell();
        if (st.shell_info.active_shell_exe == "explorer.exe" || st.shell_info.active_shell_exe.empty()) {
            st.shell_info.active_shell_exe = "StarDesktop.exe (Local Shell) + explorer.exe";
        }
        starctx::enumerate_registered_extensions(st.profiler);
        starctx::populate_demo_profiler_if_sparse(st.profiler);
        st.active_tab = static_cast<starctx::StudioTab>(shot_tab % 3);
        st.preview_shift_held = shift_flag;
        bool ok = starctx::render_studio_screenshot_bmp(shot_path, st, 1280, 800);
        std::printf("Screenshot render -> %s (%s)\n", shot_path.c_str(), ok ? "OK" : "FAILED");
        rc = ok ? 0 : 1;
    } else if (mode_show || mode_bg) {
        POINT pt{};
        GetCursorPos(&pt);
        if (anchor_x >= 0) pt.x = anchor_x;
        if (anchor_y >= 0) pt.y = anchor_y;

        starctx::MenuModel model;
        auto shell = starctx::detect_active_local_shell();
        model.context.active_local_shell = shell.active_shell_exe;
        model.context.host_process = "Local Shell CLI";
        model.context.shift_held = shift_flag;
        if (mode_bg) {
            model.context.kind = starctx::ContextKind::Background;
            model.context.directory = bg_dir;
            model.context.is_git_repo = starctx::check_path_in_git_repo(bg_dir);
        } else {
            model.context.paths = show_paths;
            model.context.kind = (show_paths.size() > 1) ? starctx::ContextKind::MultiFile : starctx::ContextKind::File;
            if (!show_paths.empty()) model.context.is_git_repo = starctx::check_path_in_git_repo(show_paths.front());
        }
        auto native_items = starctx::build_native_items_for_paths(model.context, &model.total_enum_ms);
        cfg.apply_rules_and_merge(model, native_items);

        auto sel = starctx::show_interactive_popup(nullptr, model, cfg, pt.x, pt.y);
        if (sel.accepted) {
            auto act = starctx::execute_menu_item(nullptr, sel.chosen_item, model.context, sel.shift_held);
            std::printf("[StarContext] %s -> %s\n", sel.chosen_item.label.c_str(), act.message.c_str());
        }
    } else if (mode_daemon) {
        rc = run_ipc_daemon(cfg, keep_console);
    } else {
        // Default: Launch Visual Studio GUI (and auto-hide lingering console window)
        if (!keep_console) {
            HWND cw = GetConsoleWindow();
            if (cw) ShowWindow(cw, SW_HIDE);
            FreeConsole();
        }
        starctx::StudioAppState st;
        st.cfg = cfg;
        st.config_path = cfg_path;
        st.shell_info = starctx::detect_active_local_shell();
        starctx::enumerate_registered_extensions(st.profiler);
        starctx::populate_demo_profiler_if_sparse(st.profiler);
        rc = starctx::run_studio_gui(st);
    }

    CoUninitialize();
    return rc;
}
