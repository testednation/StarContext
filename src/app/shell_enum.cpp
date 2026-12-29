#include "shell_enum.h"
#include "../common/config.h"

#include <shlobj.h>
#include <shlwapi.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cstdio>

namespace starctx {

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring ws(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), ws.data(), needed);
    return ws;
}

std::string wide_to_utf8(const std::wstring& ws) {
    if (ws.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), static_cast<int>(ws.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

static std::string read_reg_string(HKEY root, const wchar_t* subkey, const wchar_t* valname) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) return {};
    wchar_t buf[512]{};
    DWORD sz = sizeof(buf);
    DWORD type = 0;
    std::string out;
    if (RegQueryValueExW(hKey, valname, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &sz) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ)) {
        out = wide_to_utf8(buf);
    }
    RegCloseKey(hKey);
    return out;
}

bool is_win11_unified_classic_mode_enabled() {
    HKEY hKey = nullptr;
    LONG rc = RegOpenKeyExW(
        HKEY_CURRENT_USER,
        L"Software\\Classes\\CLSID\\{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}\\InprocServer32",
        0, KEY_READ, &hKey);
    if (rc == ERROR_SUCCESS) {
        RegCloseKey(hKey);
        return true;
    }
    return false;
}

bool set_win11_unified_classic_mode(bool enable) {
    if (enable) {
        HKEY hKey = nullptr;
        LONG rc = RegCreateKeyExW(
            HKEY_CURRENT_USER,
            L"Software\\Classes\\CLSID\\{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}\\InprocServer32",
            0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr);
        if (rc != ERROR_SUCCESS) return false;
        const wchar_t empty[] = L"";
        RegSetValueExW(hKey, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(empty), sizeof(empty));
        RegCloseKey(hKey);
        return true;
    } else {
        RegDeleteKeyW(HKEY_CURRENT_USER,
                      L"Software\\Classes\\CLSID\\{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}\\InprocServer32");
        RegDeleteKeyW(HKEY_CURRENT_USER,
                      L"Software\\Classes\\CLSID\\{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}");
        return true;
    }
}

LocalShellInfo detect_active_local_shell() {
    LocalShellInfo info;
    info.winlogon_hkcu_shell = read_reg_string(
        HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", L"Shell");
    info.winlogon_hklm_shell = read_reg_string(
        HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", L"Shell");
    info.win11_unified_bypass_enabled = is_win11_unified_classic_mode_enabled();

    HWND shellWnd = GetShellWindow();
    if (!shellWnd) shellWnd = FindWindowW(L"Progman", nullptr);
    DWORD shellPid = 0;
    if (shellWnd) {
        GetWindowThreadProcessId(shellWnd, &shellPid);
        info.shell_window_pid = shellPid;
    }

    Config default_cfg = Config::make_default();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe)) {
            do {
                std::string exe = wide_to_utf8(pe.szExeFile);
                if (shellPid != 0 && pe.th32ProcessID == shellPid) {
                    info.active_shell_exe = exe;
                }
                std::string low = to_lower_ascii(exe);
                for (const auto& allowed : default_cfg.shell_allowlist) {
                    if (to_lower_ascii(allowed) == low) {
                        if (std::find(info.running_shell_hosts.begin(), info.running_shell_hosts.end(), exe) ==
                            info.running_shell_hosts.end()) {
                            info.running_shell_hosts.push_back(exe);
                        }
                        break;
                    }
                }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }

    if (info.active_shell_exe.empty()) {
        if (!info.winlogon_hkcu_shell.empty()) info.active_shell_exe = info.winlogon_hkcu_shell;
        else if (!info.winlogon_hklm_shell.empty()) info.active_shell_exe = info.winlogon_hklm_shell;
        else info.active_shell_exe = "explorer.exe";
    }

    info.is_custom_local_shell = (to_lower_ascii(info.active_shell_exe).find("explorer.exe") == std::string::npos);
    return info;
}

static void scan_shellex_key(HKEY root, const wchar_t* subkey, const char* scope_label, ShellProfiler& profiler) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) return;

    wchar_t nameBuf[256]{};
    DWORD idx = 0;
    while (true) {
        DWORD nameLen = 255;
        DWORD t0 = GetTickCount();
        LONG rc = RegEnumKeyExW(hKey, idx++, nameBuf, &nameLen, nullptr, nullptr, nullptr, nullptr);
        if (rc != ERROR_SUCCESS) break;

        std::wstring full = std::wstring(subkey) + L"\\" + nameBuf;
        std::string clsid = read_reg_string(root, full.c_str(), nullptr);
        std::string dll_path;
        if (!clsid.empty() && clsid.front() == '{') {
            std::wstring clsidKey = L"CLSID\\" + utf8_to_wide(clsid) + L"\\InprocServer32";
            dll_path = read_reg_string(HKEY_CLASSES_ROOT, clsidKey.c_str(), nullptr);
        }
        DWORD elapsed = GetTickCount() - t0;
        profiler.record(wide_to_utf8(nameBuf), clsid, dll_path, scope_label, elapsed, false);
    }
    RegCloseKey(hKey);
}

void enumerate_registered_extensions(ShellProfiler& profiler) {
    profiler.clear();
    scan_shellex_key(HKEY_CLASSES_ROOT, L"*\\shellex\\ContextMenuHandlers", "All Files (*)", profiler);
    scan_shellex_key(HKEY_CLASSES_ROOT, L"Directory\\shellex\\ContextMenuHandlers", "Folder", profiler);
    scan_shellex_key(HKEY_CLASSES_ROOT, L"Directory\\Background\\shellex\\ContextMenuHandlers", "Folder Background", profiler);
    scan_shellex_key(HKEY_CLASSES_ROOT, L"Drive\\shellex\\ContextMenuHandlers", "Drive", profiler);
}

bool check_path_in_git_repo(const std::string& path) {
    if (path.empty()) return false;
    std::string cur = path;
    // Strip trailing slash
    while (cur.size() > 3 && (cur.back() == '\\' || cur.back() == '/')) cur.pop_back();

    for (int depth = 0; depth < 8 && !cur.empty(); ++depth) {
        std::wstring probe = utf8_to_wide(cur + "\\.git");
        DWORD attr = GetFileAttributesW(probe.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES) return true;
        size_t pos = cur.find_last_of("\\/");
        if (pos == std::string::npos || pos < 2) break;
        cur.resize(pos);
    }
    return false;
}

std::vector<MenuItem> build_native_items_for_paths(const SelectionContext& ctx, uint32_t* out_enum_ms) {
    DWORD t0 = GetTickCount();
    std::vector<MenuItem> items;

    // Attempt live Win32 IContextMenu enumeration when given a real local filesystem path
    if (!ctx.paths.empty() && ctx.kind != ContextKind::Background && ctx.kind != ContextKind::Desktop) {
        std::wstring wpath = utf8_to_wide(ctx.paths.front());
        DWORD attr = GetFileAttributesW(wpath.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES) {
            PIDLIST_ABSOLUTE pidl = nullptr;
            if (SUCCEEDED(SHParseDisplayName(wpath.c_str(), nullptr, &pidl, 0, nullptr)) && pidl) {
                IShellFolder* psf = nullptr;
                PCUITEMID_CHILD child = nullptr;
                if (SUCCEEDED(SHBindToParent(pidl, IID_IShellFolder, reinterpret_cast<void**>(&psf), &child)) && psf) {
                    IContextMenu* pcm = nullptr;
                    if (SUCCEEDED(psf->GetUIObjectOf(nullptr, 1, &child, IID_IContextMenu, nullptr, reinterpret_cast<void**>(&pcm))) && pcm) {
                        HMENU hMenu = CreatePopupMenu();
                        if (hMenu) {
                            UINT flags = CMF_NORMAL | (ctx.shift_held ? CMF_EXTENDEDVERBS : 0);
                            if (SUCCEEDED(pcm->QueryContextMenu(hMenu, 0, 1, 0x7FFF, flags))) {
                                int cnt = GetMenuItemCount(hMenu);
                                for (int i = 0; i < cnt && i < 64; ++i) {
                                    MENUITEMINFOW mii{};
                                    mii.cbSize = sizeof(mii);
                                    mii.fMask = MIIM_ID | MIIM_FTYPE | MIIM_STATE | MIIM_SUBMENU | MIIM_STRING;
                                    wchar_t text[256]{};
                                    mii.dwTypeData = text;
                                    mii.cch = 255;
                                    if (!GetMenuItemInfoW(hMenu, static_cast<UINT>(i), TRUE, &mii)) continue;

                                    MenuItem mi;
                                    mi.id = mii.wID;
                                    mi.native_cmd_id = mii.wID;
                                    mi.enabled = (mii.fState & (MFS_DISABLED | MFS_GRAYED)) == 0;
                                    mi.checked = (mii.fState & MFS_CHECKED) != 0;
                                    mi.is_default = (mii.fState & MFS_DEFAULT) != 0;
                                    if (mii.fType & MFT_SEPARATOR) {
                                        mi.kind = ActionKind::Separator;
                                    } else {
                                        mi.label = wide_to_utf8(text);
                                        // Strip '&' mnemonics for clean rendering
                                        std::string clean;
                                        for (char ch : mi.label) if (ch != '&') clean.push_back(ch);
                                        mi.label = clean;
                                        mi.kind = mii.hSubMenu ? ActionKind::Submenu : ActionKind::NativeMenuId;
                                        mi.icon_glyph = mii.hSubMenu ? "DIR" : "APP";
                                    }
                                    if (mi.kind == ActionKind::Separator || !mi.label.empty()) {
                                        items.push_back(std::move(mi));
                                    }
                                }
                            }
                            DestroyMenu(hMenu);
                        }
                        pcm->Release();
                    }
                    psf->Release();
                }
                CoTaskMemFree(pidl);
            }
        }
    }

    // Populate clean baseline shell actions if no native COM menu items were returned
    if (items.empty()) {
        auto add = [&](uint32_t id, const char* lbl, const char* shift_lbl, const char* glyph,
                       const char* cmd, const char* shift_cmd, const char* sc,
                       ActionKind kind = ActionKind::ShellVerb, bool is_def = false, uint32_t lat = 0,
                       const char* ext = "") {
            MenuItem mi;
            mi.id = id;
            mi.key = std::string("shell.") + std::to_string(id);
            mi.label = lbl;
            mi.shift_label = shift_lbl;
            mi.icon_glyph = glyph;
            mi.command = cmd;
            mi.shift_command = shift_cmd;
            mi.shortcut = sc;
            mi.kind = kind;
            mi.is_default = is_def;
            mi.latency_ms = lat;
            mi.source_extension = ext;
            items.push_back(std::move(mi));
        };

        if (ctx.kind == ContextKind::Background || ctx.kind == ContextKind::Desktop) {
            add(101, "Refresh Shell View",       "Force Icon Cache Refresh", "REF",  "builtin:refresh",     "builtin:refresh",      "F5",   ActionKind::Builtin, true, 2);
            add(102, "New File / Folder...",     "New Markdown Document",    "NEW",  "builtin:new_file",    "builtin:new_file",     "Ctrl+N", ActionKind::Builtin, false, 4);
            add(103, "Paste Here",               "Paste as Symlink",         "PST",  "builtin:paste",       "builtin:paste_symlink","Ctrl+V", ActionKind::Builtin, false, 3);
            add(104, "Display / Shell Settings", "Open StarContext Studio",  "GEAR", "builtin:studio",      "builtin:studio",       "",     ActionKind::Builtin, false, 5);
        } else {
            add(201, "Open",                     "Run as Administrator",     "OPEN", "builtin:open",        "builtin:runas",        "Enter", ActionKind::Builtin, true, 4);
            add(202, "Open With...",             "Choose Default App",       "APP",  "builtin:open_with",   "builtin:open_with",    "",      ActionKind::Builtin, false, 6);
            add(203, "Edit in Default Editor",   "Edit Elevated",            "EDIT", "builtin:edit",        "builtin:edit_admin",   "",      ActionKind::Builtin, false, 5);
            MenuItem sep; sep.kind = ActionKind::Separator; items.push_back(sep);
            add(204, "Compress to Archive...",   "Extract Here (Fast)",      "ZIP",  "builtin:compress",    "builtin:extract",      "",      ActionKind::ExplorerCommand, false, 18, "7-Zip Shell");
            add(205, "OneDrive Sync Status",     "Free Up Space",            "CLD",  "builtin:noop",        "builtin:noop",         "",      ActionKind::NativeMenuId, false, 285, "OneDrive");
            add(206, "Give access to",           "Share Permissions",        "SHR",  "builtin:noop",        "builtin:noop",         "",      ActionKind::NativeMenuId, false, 14, "Give access to");
            add(207, "Restore previous versions","Shadow Copies",            "HIST", "builtin:noop",        "builtin:noop",         "",      ActionKind::NativeMenuId, false, 19, "Restore previous versions");
        }
    }

    if (out_enum_ms) {
        *out_enum_ms = static_cast<uint32_t>(GetTickCount() - t0);
    }
    return items;
}

} // namespace starctx
