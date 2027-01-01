#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>

namespace starctx {

struct CodeIntegrityStatus {
    bool queried = false;
    bool ci_enabled = false;
    bool test_signing = false;
    bool hvci_umci = false;
    uint32_t raw_options = 0;
};

struct PeExportEntry {
    uint16_t ordinal = 0;
    std::string name;
    bool is_forwarded = false;
};

struct SysTargetStatus {
    std::string id;             // "windows.ui.fileexplorer", "explorerframe", "shell32", "uxtheme"
    std::string dll_name;       // "windows.ui.fileexplorer.dll", etc.
    std::string orig_name;      // "windows.ui.fileexplorer.orig.dll", etc.
    std::string role_desc;      // Human-readable role in Windows context menu stack
    std::string intercept_syms; // Intercepted symbols (e.g. "CDefFolderMenu_Create2, SHCreateDefaultContextMenu")
    std::string full_path;
    bool exists = false;
    bool backup_exists = false; // True when replaced & stock backup preserved
    size_t export_count = 0;
    bool is_pe64 = false;
};

CodeIntegrityStatus query_code_integrity_status();

bool inspect_pe_exports(const std::wstring& dll_path, std::vector<PeExportEntry>& out_exports,
                        bool& out_is_pe64, std::wstring& err_msg);

std::vector<SysTargetStatus> query_all_system_targets(const std::wstring& test_root = L"");

int inspect_system_binary(const std::wstring& target, const std::wstring& test_root = L"",
                          std::string* out_summary = nullptr);

int generate_system_proxy_def(const std::wstring& target, const std::wstring& out_dir,
                              const std::wstring& test_root = L"", std::string* out_summary = nullptr);

int replace_system_binary(const std::wstring& target, const std::wstring& proxy_dll_path,
                          const std::wstring& test_root = L"", bool dry_run = false,
                          bool force = false, std::string* out_summary = nullptr);

int restore_system_binary(const std::wstring& target, const std::wstring& test_root = L"",
                          std::string* out_summary = nullptr);

} // namespace starctx
