#define STARCONTEXT_HOOK_EXPORTS
#include "../sdk/starcontext_api.h"
#include "../common/version.h"
#include "../common/config.h"
#include "../common/ipc_protocol.h"

#include <windows.h>
#include <shlwapi.h>
#include <tlhelp32.h>
#include <cstring>
#include <string>
#include <vector>

namespace {

// Shared state across processes mapped into the hook DLL (classic Win32 shared section)
#ifdef __GNUC__
__attribute__((section(".shared"), shared))
#endif
unsigned int g_shared_scope = SC_SCOPE_DEFAULT;

#ifdef __GNUC__
__attribute__((section(".shared"), shared))
#endif
HHOOK g_shared_hook = nullptr;

#ifdef __GNUC__
__attribute__((section(".shared"), shared))
#endif
LONG g_shared_hook_active = 0;

HINSTANCE g_hInst = nullptr;
volatile LONG g_last_latency_ms = 0;
volatile LONG g_iat_patched = 0;

using TrackPopupMenuEx_t = BOOL(WINAPI*)(HMENU, UINT, int, int, HWND, LPTPMPARAMS);
using TrackPopupMenu_t   = BOOL(WINAPI*)(HMENU, UINT, int, int, int, HWND, const RECT*);

TrackPopupMenuEx_t g_orig_TrackPopupMenuEx = nullptr;
TrackPopupMenu_t   g_orig_TrackPopupMenu   = nullptr;

std::string wide_to_utf8(const std::wstring& ws) {
    if (ws.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), static_cast<int>(ws.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::string get_current_process_exe_utf8() {
    wchar_t buf[MAX_PATH * 2]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    if (n == 0) return {};
    return wide_to_utf8(std::wstring(buf, n));
}

std::string detect_local_shell_exe() {
    // 1. Check active shell window owner process (works for explorer.exe, StarDesktop.exe, ModernShell.exe, Cairo, etc.)
    HWND shellWnd = GetShellWindow();
    if (!shellWnd) shellWnd = FindWindowW(L"Progman", nullptr);
    if (shellWnd) {
        DWORD pid = 0;
        GetWindowThreadProcessId(shellWnd, &pid);
        if (pid != 0) {
            HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (snap != INVALID_HANDLE_VALUE) {
                PROCESSENTRY32W pe{};
                pe.dwSize = sizeof(pe);
                if (Process32FirstW(snap, &pe)) {
                    do {
                        if (pe.th32ProcessID == pid) {
                            CloseHandle(snap);
                            return wide_to_utf8(pe.szExeFile);
                        }
                    } while (Process32NextW(snap, &pe));
                }
                CloseHandle(snap);
            }
        }
    }

    // 2. Fallback to HKCU / HKLM Winlogon\Shell registry value
    auto read_shell_reg = [](HKEY root) -> std::string {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(root, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
            return {};
        }
        wchar_t val[512]{};
        DWORD sz = sizeof(val);
        DWORD type = 0;
        std::string res;
        if (RegQueryValueExW(hKey, L"Shell", nullptr, &type, reinterpret_cast<LPBYTE>(val), &sz) == ERROR_SUCCESS &&
            (type == REG_SZ || type == REG_EXPAND_SZ)) {
            std::wstring ws(val);
            // Strip quotes/arguments if custom shell includes flags
            if (!ws.empty() && ws.front() == L'"') {
                size_t endq = ws.find(L'"', 1);
                if (endq != std::wstring::npos) ws = ws.substr(1, endq - 1);
            } else {
                size_t sp = ws.find(L' ');
                if (sp != std::wstring::npos) ws = ws.substr(0, sp);
            }
            res = wide_to_utf8(ws);
        }
        RegCloseKey(hKey);
        return res;
    };

    std::string user_shell = read_shell_reg(HKEY_CURRENT_USER);
    if (!user_shell.empty()) return user_shell;
    std::string machine_shell = read_shell_reg(HKEY_LOCAL_MACHINE);
    if (!machine_shell.empty()) return machine_shell;
    return "explorer.exe";
}

bool window_looks_like_shell_or_dialog(HWND hwnd) {
    if (!hwnd) return false;
    wchar_t cls[128]{};
    if (GetClassNameW(hwnd, cls, 128) > 0) {
        if (wcscmp(cls, L"SHELLDLL_DefView") == 0 ||
            wcscmp(cls, L"DirectUIHWND") == 0 ||
            wcscmp(cls, L"SysListView32") == 0 ||
            wcscmp(cls, L"SysTreeView32") == 0 ||
            wcscmp(cls, L"CabinetWClass") == 0 ||
            wcscmp(cls, L"ExploreWClass") == 0 ||
            wcscmp(cls, L"Progman") == 0 ||
            wcscmp(cls, L"WorkerW") == 0 ||
            wcscmp(cls, L"Shell_TrayWnd") == 0 ||
            wcscmp(cls, L"#32770") == 0) {
            return true;
        }
    }
    // Check if an ancestor is a common file dialog (#32770) or shell view
    HWND root = GetAncestor(hwnd, GA_ROOT);
    if (root && root != hwnd && GetClassNameW(root, cls, 128) > 0) {
        if (wcscmp(cls, L"#32770") == 0 && FindWindowExW(root, nullptr, L"SHELLDLL_DefView", nullptr) != nullptr) {
            return true;
        }
    }
    return false;
}

void serialize_hmenu_recursive(HMENU hMenu, int depth, std::vector<starctx::IpcPopupRequest::WireItem>& out) {
    if (!hMenu || depth > 2) return;
    int count = GetMenuItemCount(hMenu);
    if (count <= 0 || count > 256) return;

    for (int i = 0; i < count; ++i) {
        MENUITEMINFOW mii{};
        mii.cbSize = sizeof(mii);
        mii.fMask = MIIM_ID | MIIM_FTYPE | MIIM_STATE | MIIM_SUBMENU | MIIM_STRING;
        wchar_t text[256]{};
        mii.dwTypeData = text;
        mii.cch = 255;
        if (!GetMenuItemInfoW(hMenu, static_cast<UINT>(i), TRUE, &mii)) continue;

        starctx::IpcPopupRequest::WireItem wi;
        wi.cmd_id = mii.wID;
        wi.depth = depth;
        wi.is_separator = (mii.fType & MFT_SEPARATOR) != 0;
        wi.is_submenu = (mii.hSubMenu != nullptr);
        wi.enabled = (mii.fState & (MFS_DISABLED | MFS_GRAYED)) == 0;
        wi.checked = (mii.fState & MFS_CHECKED) != 0;
        wi.is_default = (mii.fState & MFS_DEFAULT) != 0;
        wi.label = wide_to_utf8(text);

        if (!wi.is_separator && wi.label.empty() && !wi.is_submenu) {
            // Owner-drawn item without text string; label cleanly so it isn't invisible
            wi.label = "Shell Action #" + std::to_string(wi.cmd_id);
        }
        out.push_back(wi);
        if (mii.hSubMenu) {
            serialize_hmenu_recursive(mii.hSubMenu, depth + 1, out);
        }
    }
}

bool send_ipc_popup_request(const starctx::IpcPopupRequest& req, starctx::IpcPopupResponse& res) {
    DWORD t0 = GetTickCount();
    // Fast check: don't stall host shell if daemon isn't running!
    if (!WaitNamedPipeW(STARCONTEXT_PIPE_NAME, 120)) {
        return false;
    }
    HANDLE hPipe = CreateFileW(
        STARCONTEXT_PIPE_NAME,
        GENERIC_READ | GENERIC_WRITE,
        0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (hPipe == INVALID_HANDLE_VALUE) {
        return false;
    }

    std::string wire = starctx::serialize_ipc_request(req);
    DWORD written = 0;
    BOOL ok = WriteFile(hPipe, wire.data(), static_cast<DWORD>(wire.size()), &written, nullptr);
    if (!ok || written != wire.size()) {
        CloseHandle(hPipe);
        return false;
    }

    std::string reply;
    char buf[512];
    DWORD readBytes = 0;
    while (ReadFile(hPipe, buf, sizeof(buf) - 1, &readBytes, nullptr) && readBytes > 0) {
        buf[readBytes] = '\0';
        reply.append(buf, readBytes);
        if (reply.find('\n') != std::string::npos) break;
    }
    CloseHandle(hPipe);

    DWORD elapsed = GetTickCount() - t0;
    InterlockedExchange(&g_last_latency_ms, static_cast<LONG>(elapsed));

    return starctx::deserialize_ipc_response(reply, res);
}

BOOL WINAPI Hooked_TrackPopupMenuEx(HMENU hMenu, UINT uFlags, int x, int y, HWND hwnd, LPTPMPARAMS lptpm) {
    // Instant Escape Hatch: Ctrl+Alt+RightClick always opens native Windows menu untouched!
    if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000)) {
        return g_orig_TrackPopupMenuEx ? g_orig_TrackPopupMenuEx(hMenu, uFlags, x, y, hwnd, lptpm)
                                       : TrackPopupMenuEx(hMenu, uFlags, x, y, hwnd, lptpm);
    }

    starctx::Config cfg = starctx::Config::make_default();
    cfg.hook_scope = g_shared_scope;
    std::string proc = get_current_process_exe_utf8();
    std::string local_shell = detect_local_shell_exe();
    bool is_shell_wnd = window_looks_like_shell_or_dialog(hwnd);

    if (cfg.is_process_eligible(proc, local_shell, is_shell_wnd)) {
        starctx::IpcPopupRequest req;
        req.host_pid = GetCurrentProcessId();
        req.host_process = proc;
        req.x = x;
        req.y = y;
        req.flags = uFlags;
        serialize_hmenu_recursive(hMenu, 0, req.menu_items);

        if (!req.menu_items.empty()) {
            starctx::IpcPopupResponse res;
            if (send_ipc_popup_request(req, res) && res.handled) {
                if (res.invoke_native_id && res.selected_cmd_id != 0) {
                    if (uFlags & TPM_RETURNCMD) {
                        return static_cast<BOOL>(res.selected_cmd_id);
                    }
                    if (hwnd) {
                        PostMessageW(hwnd, WM_COMMAND, MAKEWPARAM(res.selected_cmd_id, 0), 0);
                    }
                    return TRUE;
                }
                return (uFlags & TPM_RETURNCMD) ? 0 : TRUE;
            }
        }
    }

    return g_orig_TrackPopupMenuEx ? g_orig_TrackPopupMenuEx(hMenu, uFlags, x, y, hwnd, lptpm)
                                   : TrackPopupMenuEx(hMenu, uFlags, x, y, hwnd, lptpm);
}

BOOL WINAPI Hooked_TrackPopupMenu(HMENU hMenu, UINT uFlags, int x, int y, int /*nReserved*/, HWND hwnd, const RECT* /*prcRect*/) {
    return Hooked_TrackPopupMenuEx(hMenu, uFlags, x, y, hwnd, nullptr);
}

// Clean PE Import Address Table (IAT) hook for a loaded module
bool patch_module_iat(HMODULE hMod, const char* dllName, const char* funcName, void* replacement, void** outOrig) {
    if (!hMod) return false;
    auto* base = reinterpret_cast<uint8_t*>(hMod);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;

    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (dir.VirtualAddress == 0 || dir.Size == 0) return false;

    auto* imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
    for (; imp->Name != 0; ++imp) {
        const char* modName = reinterpret_cast<const char*>(base + imp->Name);
        if (_stricmp(modName, dllName) != 0) continue;

        auto* origThunk = reinterpret_cast<IMAGE_THUNK_DATA*>(
            base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        auto* iatThunk = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);

        for (; origThunk->u1.AddressOfData != 0; ++origThunk, ++iatThunk) {
            if (IMAGE_SNAP_BY_ORDINAL(origThunk->u1.Ordinal)) continue;
            auto* byName = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + origThunk->u1.AddressOfData);
            if (std::strcmp(reinterpret_cast<const char*>(byName->Name), funcName) == 0) {
                DWORD oldProt = 0;
                if (VirtualProtect(&iatThunk->u1.Function, sizeof(void*), PAGE_READWRITE, &oldProt)) {
                    if (outOrig && !*outOrig) {
                        *outOrig = reinterpret_cast<void*>(iatThunk->u1.Function);
                    }
                    iatThunk->u1.Function = reinterpret_cast<ULONG_PTR>(replacement);
                    VirtualProtect(&iatThunk->u1.Function, sizeof(void*), oldProt, &oldProt);
                    return true;
                }
            }
        }
    }
    return false;
}

void ensure_iat_hooks_installed() {
    if (InterlockedCompareExchange(&g_iat_patched, 1, 0) != 0) return;

    HMODULE hUser32 = GetModuleHandleW(L"user32.dll");
    if (hUser32) {
        g_orig_TrackPopupMenuEx = reinterpret_cast<TrackPopupMenuEx_t>(GetProcAddress(hUser32, "TrackPopupMenuEx"));
        g_orig_TrackPopupMenu   = reinterpret_cast<TrackPopupMenu_t>(GetProcAddress(hUser32, "TrackPopupMenu"));
    }

    // Patch main host executable (explorer.exe, StarDesktop.exe, ModernShell.exe, file managers, etc.)
    // plus key shell DLLs (shell32.dll, comdlg32.dll, explorerframe.dll) when loaded.
    const wchar_t* targets[] = {
        nullptr, // main exe
        L"shell32.dll",
        L"explorerframe.dll",
        L"comdlg32.dll",
    };
    for (const wchar_t* mod : targets) {
        HMODULE hm = GetModuleHandleW(mod);
        if (!hm) continue;
        patch_module_iat(hm, "user32.dll", "TrackPopupMenuEx", reinterpret_cast<void*>(&Hooked_TrackPopupMenuEx), nullptr);
        patch_module_iat(hm, "user32.dll", "TrackPopupMenu",   reinterpret_cast<void*>(&Hooked_TrackPopupMenu),   nullptr);
    }
}

} // namespace

// Exported WH_CALLWNDPROC hook callback for attaching to local shells & file dialogs
extern "C" STARCTX_API LRESULT CALLBACK StarContext_HookProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode >= 0 && g_shared_hook_active && InterlockedCompareExchange(&g_iat_patched, 0, 0) == 0) {
        if (StarContext_IsProcessEligible()) {
            ensure_iat_hooks_installed();
        }
    }
    return CallNextHookEx(g_shared_hook, nCode, wParam, lParam);
}

extern "C" STARCTX_API BOOL __stdcall StarContext_IsProcessEligible(void) {
    starctx::Config cfg = starctx::Config::make_default();
    cfg.hook_scope = g_shared_scope;
    std::string proc = get_current_process_exe_utf8();
    std::string local_shell = detect_local_shell_exe();
    return cfg.is_process_eligible(proc, local_shell, false) ? TRUE : FALSE;
}

extern "C" STARCTX_API BOOL __stdcall StarContext_InstallHook(unsigned int scopeFlags) {
    g_shared_scope = scopeFlags;
    if (g_shared_hook) return TRUE;
    g_shared_hook = SetWindowsHookExW(WH_CALLWNDPROC, StarContext_HookProc, g_hInst, 0);
    if (!g_shared_hook) return FALSE;
    InterlockedExchange(&g_shared_hook_active, 1);
    return TRUE;
}

extern "C" STARCTX_API BOOL __stdcall StarContext_UninstallHook(void) {
    InterlockedExchange(&g_shared_hook_active, 0);
    if (g_shared_hook) {
        UnhookWindowsHookEx(g_shared_hook);
        g_shared_hook = nullptr;
    }
    return TRUE;
}

extern "C" STARCTX_API BOOL __stdcall StarContext_TrackPopupMenuEx(
    HMENU hMenu, UINT uFlags, int x, int y, HWND hwnd, LPTPMPARAMS lptpm) {
    return Hooked_TrackPopupMenuEx(hMenu, uFlags, x, y, hwnd, lptpm);
}

extern "C" STARCTX_API int __stdcall StarContext_ShowForPathsW(
    HWND /*owner*/, const wchar_t* const* paths, int pathCount, int screenX, int screenY, unsigned int flags) {
    starctx::IpcPopupRequest req;
    req.host_pid = GetCurrentProcessId();
    req.host_process = get_current_process_exe_utf8();
    req.x = screenX;
    req.y = screenY;
    req.flags = flags;
    for (int i = 0; i < pathCount && paths && paths[i]; ++i) {
        req.paths.push_back(wide_to_utf8(paths[i]));
    }
    starctx::IpcPopupResponse res;
    if (!send_ipc_popup_request(req, res)) return -1;
    return res.handled ? static_cast<int>(res.selected_cmd_id ? res.selected_cmd_id : 1) : 0;
}

extern "C" STARCTX_API int __stdcall StarContext_ShowForBackgroundW(
    HWND /*owner*/, const wchar_t* dirPath, int screenX, int screenY, unsigned int flags) {
    starctx::IpcPopupRequest req;
    req.host_pid = GetCurrentProcessId();
    req.host_process = get_current_process_exe_utf8();
    req.x = screenX;
    req.y = screenY;
    req.flags = flags | STARCTX_SHOW_BACKGROUND;
    if (dirPath) req.directory = wide_to_utf8(dirPath);
    starctx::IpcPopupResponse res;
    if (!send_ipc_popup_request(req, res)) return -1;
    return res.handled ? static_cast<int>(res.selected_cmd_id ? res.selected_cmd_id : 1) : 0;
}

extern "C" STARCTX_API unsigned int __stdcall StarContext_GetLastLatencyMs(void) {
    return static_cast<unsigned int>(InterlockedCompareExchange(&g_last_latency_ms, 0, 0));
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID /*lpvReserved*/) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        g_hInst = hinstDLL;
        DisableThreadLibraryCalls(hinstDLL);
    }
    return TRUE;
}
