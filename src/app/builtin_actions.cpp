#include "builtin_actions.h"
#include "shell_enum.h"
#include "../common/hash.h"

#include <shellapi.h>
#include <fstream>
#include <vector>

namespace starctx {

bool copy_utf8_to_clipboard(HWND owner, const std::string& text) {
    std::wstring ws = utf8_to_wide(text);
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    size_t bytes = (ws.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!hMem) {
        CloseClipboard();
        return false;
    }
    void* dst = GlobalLock(hMem);
    if (dst) {
        std::memcpy(dst, ws.c_str(), bytes);
        GlobalUnlock(hMem);
        SetClipboardData(CF_UNICODETEXT, hMem);
    } else {
        GlobalFree(hMem);
    }
    CloseClipboard();
    return true;
}

static bool compute_file_hash(const std::string& path, bool sha256_mode, std::string& out_hex) {
    HANDLE hFile = CreateFileW(utf8_to_wide(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;
    std::vector<uint8_t> buf(65536);
    DWORD readBytes = 0;
    if (sha256_mode) {
        Sha256 h;
        while (ReadFile(hFile, buf.data(), static_cast<DWORD>(buf.size()), &readBytes, nullptr) && readBytes > 0) {
            h.update(buf.data(), readBytes);
        }
        out_hex = h.final_hex();
    } else {
        Md5 h;
        while (ReadFile(hFile, buf.data(), static_cast<DWORD>(buf.size()), &readBytes, nullptr) && readBytes > 0) {
            h.update(buf.data(), readBytes);
        }
        out_hex = h.final_hex();
    }
    CloseHandle(hFile);
    return true;
}

static void launch_shell_verb(HWND owner, const std::wstring& verb, const std::wstring& file,
                              const std::wstring& params, const std::wstring& dir, int show_cmd = SW_SHOWNORMAL) {
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_INVOKEIDLIST | SEE_MASK_FLAG_NO_UI;
    sei.hwnd = owner;
    sei.lpVerb = verb.empty() ? nullptr : verb.c_str();
    sei.lpFile = file.c_str();
    sei.lpParameters = params.empty() ? nullptr : params.c_str();
    sei.lpDirectory = dir.empty() ? nullptr : dir.c_str();
    sei.nShow = show_cmd;
    ShellExecuteExW(&sei);
}

ActionResult execute_menu_item(HWND owner, const MenuItem& item, const SelectionContext& ctx, bool shift_held) {
    std::string cmd = (shift_held && !item.shift_command.empty()) ? item.shift_command : item.command;
    std::string first_path = ctx.paths.empty() ? ctx.directory : ctx.paths.front();
    std::string dir = !ctx.directory.empty() ? ctx.directory : expand_template("{dir}", ctx);

    if (cmd == "builtin:copy_path") {
        std::string text;
        for (size_t i = 0; i < ctx.paths.size(); ++i) {
            if (i > 0) text += "\r\n";
            text += ctx.paths[i];
        }
        if (text.empty()) text = dir;
        bool ok = copy_utf8_to_clipboard(owner, text);
        return {ok, ok ? ("Copied path: " + text) : "Clipboard busy"};
    }

    if (cmd == "builtin:copy_path_posix") {
        std::string posix = expand_template("{posix_path}", ctx);
        bool ok = copy_utf8_to_clipboard(owner, posix);
        return {ok, ok ? ("Copied POSIX path: " + posix) : "Clipboard busy"};
    }

    if (cmd == "builtin:hash_sha256" || cmd == "builtin:hash_md5") {
        bool is_sha = (cmd == "builtin:hash_sha256");
        std::string hex;
        if (!first_path.empty() && compute_file_hash(first_path, is_sha, hex)) {
            copy_utf8_to_clipboard(owner, hex);
            return {true, std::string(is_sha ? "SHA-256: " : "MD5: ") + hex};
        }
        return {false, "Unable to open file for hashing"};
    }

    if (cmd == "builtin:unblock") {
        int unblocked = 0;
        for (const auto& p : ctx.paths) {
            std::wstring ads = utf8_to_wide(p) + L":Zone.Identifier";
            if (DeleteFileW(ads.c_str())) ++unblocked;
        }
        return {true, "Removed Zone.Identifier from " + std::to_string(unblocked) + " file(s)"};
    }

    if (cmd == "builtin:terminal" || cmd == "builtin:terminal_admin") {
        std::wstring verb = (cmd == "builtin:terminal_admin") ? L"runas" : L"open";
        std::wstring wdir = utf8_to_wide(dir);
        launch_shell_verb(owner, verb, L"cmd.exe", L"/k cd /d \"" + wdir + L"\"", wdir);
        return {true, "Launched terminal in " + dir};
    }

    if (cmd == "builtin:open" || cmd == "builtin:runas") {
        if (!first_path.empty()) {
            launch_shell_verb(owner, (cmd == "builtin:runas") ? L"runas" : L"open",
                              utf8_to_wide(first_path), L"", utf8_to_wide(dir));
            return {true, "Opened " + first_path};
        }
    }

    if (cmd == "builtin:properties") {
        if (!first_path.empty()) {
            launch_shell_verb(owner, L"properties", utf8_to_wide(first_path), L"", utf8_to_wide(dir));
            return {true, "Opened Properties"};
        }
    }

    if (cmd == "builtin:delete" || cmd == "builtin:delete_perm") {
        if (!ctx.paths.empty()) {
            std::wstring doubleNull;
            for (const auto& p : ctx.paths) {
                doubleNull += utf8_to_wide(p);
                doubleNull.push_back(L'\0');
            }
            doubleNull.push_back(L'\0');
            SHFILEOPSTRUCTW op{};
            op.hwnd = owner;
            op.wFunc = FO_DELETE;
            op.pFrom = doubleNull.c_str();
            op.fFlags = (cmd == "builtin:delete") ? FOF_ALLOWUNDO : 0;
            int rc = SHFileOperationW(&op);
            return {rc == 0, rc == 0 ? "Delete completed" : "Delete cancelled or failed"};
        }
    }

    if (cmd == "builtin:open_with" && !first_path.empty()) {
        launch_shell_verb(owner, L"open", L"rundll32.exe",
                          L"shell32.dll,OpenAs_RunDLL " + utf8_to_wide(first_path), utf8_to_wide(dir));
        return {true, "Opened Open With dialog"};
    }

    // Generic custom command template execution
    if (!cmd.empty() && cmd.rfind("builtin:", 0) != 0) {
        std::string expanded = expand_template(cmd, ctx);
        std::wstring wcmd = utf8_to_wide(expanded);
        std::wstring wdir = utf8_to_wide(dir);
        launch_shell_verb(owner,
                          (item.run_elevated || shift_held) ? L"runas" : L"open",
                          L"cmd.exe",
                          L"/c " + wcmd,
                          wdir,
                          item.hidden_console ? SW_HIDE : SW_SHOWNORMAL);
        return {true, "Executed: " + expanded};
    }

    return {true, "Action completed"};
}

} // namespace starctx
