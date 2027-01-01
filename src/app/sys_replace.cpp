#include "sys_replace.h"
#include "trusted_installer.h"
#include "shell_enum.h"
#include "../common/version.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwctype>

namespace starctx {

namespace {

std::wstring to_lower_w(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

// Boot-critical KnownDlls that must NEVER be replaced
bool is_forbidden_target(const std::wstring& t) {
    std::wstring l = to_lower_w(t);
    return l.find(L"kernel32") != std::wstring::npos ||
           l.find(L"kernelbase") != std::wstring::npos ||
           l.find(L"ntdll") != std::wstring::npos ||
           l.find(L"user32") != std::wstring::npos ||
           l.find(L"gdi32") != std::wstring::npos ||
           l.find(L"advapi32") != std::wstring::npos ||
           l.find(L"win32k") != std::wstring::npos;
}

struct TargetSpec {
    const char* id;
    const wchar_t* canonical;
    const wchar_t* orig_name;
    const char* role_desc;
    const char* primary_sym;
    const char* secondary_sym;
};

constexpr TargetSpec kTargets[4] = {
    {
        "windows.ui.fileexplorer",
        L"windows.ui.fileexplorer.dll",
        L"windows.ui.fileexplorer.orig.dll",
        "Win11 XAML Modern Context Menu Host",
        "DllGetClassObject",
        "DllGetActivationFactory"
    },
    {
        "explorerframe",
        L"explorerframe.dll",
        L"explorerframe.orig.dll",
        "Vista-Win11 Explorer Frame & CDefView Menu Host",
        "DllGetClassObject",
        ""
    },
    {
        "shell32",
        L"shell32.dll",
        L"shell32.orig.dll",
        "XP-Win11 Core Shell Context Menu Engine",
        "CDefFolderMenu_Create2",
        "SHCreateDefaultContextMenu"
    },
    {
        "uxtheme",
        L"uxtheme.dll",
        L"uxtheme.orig.dll",
        "XP-Win11 Classic Menu Theme & Owner-Draw Host",
        "DrawThemeBackground",
        "SetWindowTheme"
    }
};

bool resolve_target_spec(const std::wstring& target, TargetSpec& out) {
    std::wstring l = to_lower_w(target);
    for (const auto& t : kTargets) {
        std::wstring idw = utf8_to_wide(t.id);
        std::wstring can = to_lower_w(t.canonical);
        if (l == idw || l == can) {
            out = t;
            return true;
        }
    }
    return false;
}

std::wstring resolve_base_dir(const std::wstring& test_root) {
    if (!test_root.empty()) return test_root;
    wchar_t sysdir[MAX_PATH]{};
    GetSystemDirectoryW(sysdir, MAX_PATH);
    return std::wstring(sysdir);
}

bool read_file_bytes(const std::wstring& path, std::vector<uint8_t>& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER li{};
    if (!GetFileSizeEx(h, &li) || li.QuadPart <= 0 || li.QuadPart > 256LL * 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    out.resize(static_cast<size_t>(li.QuadPart));
    DWORD got = 0;
    size_t total = 0;
    while (total < out.size()) {
        DWORD chunk = static_cast<DWORD>(std::min<size_t>(out.size() - total, 16u * 1024 * 1024));
        if (!ReadFile(h, out.data() + total, chunk, &got, nullptr) || got == 0) {
            CloseHandle(h);
            return false;
        }
        total += got;
    }
    CloseHandle(h);
    return true;
}

bool rva_to_file_offset(uint32_t rva, const IMAGE_SECTION_HEADER* secs, uint16_t num_secs, size_t file_sz, size_t& out_off) {
    for (uint16_t i = 0; i < num_secs; ++i) {
        uint32_t va = secs[i].VirtualAddress;
        uint32_t sz = std::max(secs[i].Misc.VirtualSize, secs[i].SizeOfRawData);
        if (rva >= va && rva < va + sz) {
            size_t off = static_cast<size_t>(secs[i].PointerToRawData) + (rva - va);
            if (off < file_sz) {
                out_off = off;
                return true;
            }
        }
    }
    return false;
}

bool write_text_file(const std::wstring& path, const std::string& utf8) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(h, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
    CloseHandle(h);
    return ok && written == utf8.size();
}

std::string narrow_ascii(const std::wstring& w) {
    std::string s;
    s.reserve(w.size());
    for (wchar_t c : w) s.push_back((c < 128) ? static_cast<char>(c) : '?');
    return s;
}

} // namespace

CodeIntegrityStatus query_code_integrity_status() {
    CodeIntegrityStatus st{};
    struct SystemCiInfo {
        ULONG Length;
        ULONG CodeIntegrityOptions;
    };
    using FnNtQuerySysInfo = LONG(NTAPI*)(ULONG, PVOID, ULONG, PULONG);
    HMODULE hNt = GetModuleHandleW(L"ntdll.dll");
    auto fn = hNt ? reinterpret_cast<FnNtQuerySysInfo>(
                        reinterpret_cast<void*>(GetProcAddress(hNt, "NtQuerySystemInformation")))
                  : nullptr;
    if (!fn) return st;

    SystemCiInfo ci{};
    ci.Length = sizeof(ci);
    ULONG ret_len = 0;
    constexpr ULONG kSystemCodeIntegrityInformation = 103;
    if (fn(kSystemCodeIntegrityInformation, &ci, sizeof(ci), &ret_len) == 0) {
        st.queried = true;
        st.raw_options = ci.CodeIntegrityOptions;
        st.ci_enabled   = (ci.CodeIntegrityOptions & 0x00000001u) != 0;
        st.test_signing = (ci.CodeIntegrityOptions & 0x00000002u) != 0;
        st.hvci_umci    = (ci.CodeIntegrityOptions & 0x00000400u) != 0;
    }
    return st;
}

bool inspect_pe_exports(const std::wstring& dll_path, std::vector<PeExportEntry>& out_exports,
                        bool& out_is_pe64, std::wstring& err_msg) {
    out_exports.clear();
    out_is_pe64 = false;

    std::vector<uint8_t> buf;
    if (!read_file_bytes(dll_path, buf)) {
        err_msg = L"Cannot read PE file: " + dll_path;
        return false;
    }
    if (buf.size() < sizeof(IMAGE_DOS_HEADER)) { err_msg = L"File too small for DOS header"; return false; }
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(buf.data());
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) { err_msg = L"Invalid MZ signature"; return false; }

    size_t nt_off = static_cast<size_t>(dos->e_lfanew);
    if (nt_off + sizeof(uint32_t) + sizeof(IMAGE_FILE_HEADER) + sizeof(uint16_t) > buf.size()) {
        err_msg = L"Truncated NT header";
        return false;
    }
    uint32_t sig = 0;
    std::memcpy(&sig, buf.data() + nt_off, sizeof(sig));
    if (sig != IMAGE_NT_SIGNATURE) { err_msg = L"Invalid PE signature"; return false; }

    const auto* fh = reinterpret_cast<const IMAGE_FILE_HEADER*>(buf.data() + nt_off + 4);
    size_t opt_off = nt_off + 4 + sizeof(IMAGE_FILE_HEADER);
    uint16_t opt_magic = 0;
    std::memcpy(&opt_magic, buf.data() + opt_off, sizeof(opt_magic));

    uint32_t exp_rva = 0, exp_sz = 0;
    if (opt_magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        out_is_pe64 = true;
        if (opt_off + sizeof(IMAGE_OPTIONAL_HEADER64) > buf.size()) { err_msg = L"Truncated PE64 optional header"; return false; }
        const auto* oh = reinterpret_cast<const IMAGE_OPTIONAL_HEADER64*>(buf.data() + opt_off);
        exp_rva = oh->DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
        exp_sz  = oh->DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].Size;
    } else if (opt_magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
        out_is_pe64 = false;
        if (opt_off + sizeof(IMAGE_OPTIONAL_HEADER32) > buf.size()) { err_msg = L"Truncated PE32 optional header"; return false; }
        const auto* oh = reinterpret_cast<const IMAGE_OPTIONAL_HEADER32*>(buf.data() + opt_off);
        exp_rva = oh->DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
        exp_sz  = oh->DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].Size;
    } else {
        err_msg = L"Unknown PE optional header magic";
        return false;
    }

    size_t sec_off = opt_off + fh->SizeOfOptionalHeader;
    if (sec_off + fh->NumberOfSections * sizeof(IMAGE_SECTION_HEADER) > buf.size()) {
        err_msg = L"Truncated section table";
        return false;
    }
    const auto* secs = reinterpret_cast<const IMAGE_SECTION_HEADER*>(buf.data() + sec_off);

    if (exp_rva == 0 || exp_sz == 0) return true;

    size_t exp_file_off = 0;
    if (!rva_to_file_offset(exp_rva, secs, fh->NumberOfSections, buf.size(), exp_file_off) ||
        exp_file_off + sizeof(IMAGE_EXPORT_DIRECTORY) > buf.size()) {
        err_msg = L"Cannot map Export Directory RVA";
        return false;
    }
    const auto* ed = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(buf.data() + exp_file_off);

    size_t funcs_off = 0, names_off = 0, ords_off = 0;
    if (!rva_to_file_offset(ed->AddressOfFunctions, secs, fh->NumberOfSections, buf.size(), funcs_off)) {
        err_msg = L"Cannot map AddressOfFunctions";
        return false;
    }
    bool has_names = (ed->NumberOfNames > 0) &&
                     rva_to_file_offset(ed->AddressOfNames, secs, fh->NumberOfSections, buf.size(), names_off) &&
                     rva_to_file_offset(ed->AddressOfNameOrdinals, secs, fh->NumberOfSections, buf.size(), ords_off);

    std::vector<std::string> idx_to_name(ed->NumberOfFunctions);
    if (has_names) {
        const auto* name_rvas = reinterpret_cast<const uint32_t*>(buf.data() + names_off);
        const auto* name_ords = reinterpret_cast<const uint16_t*>(buf.data() + ords_off);
        for (uint32_t i = 0; i < ed->NumberOfNames; ++i) {
            if (names_off + (i + 1) * 4 > buf.size() || ords_off + (i + 1) * 2 > buf.size()) break;
            uint16_t fidx = name_ords[i];
            if (fidx >= ed->NumberOfFunctions) continue;
            size_t s_off = 0;
            if (rva_to_file_offset(name_rvas[i], secs, fh->NumberOfSections, buf.size(), s_off)) {
                size_t max_len = std::min<size_t>(256, buf.size() - s_off);
                const char* cstr = reinterpret_cast<const char*>(buf.data() + s_off);
                size_t len = strnlen(cstr, max_len);
                idx_to_name[fidx].assign(cstr, len);
            }
        }
    }

    const auto* func_rvas = reinterpret_cast<const uint32_t*>(buf.data() + funcs_off);
    out_exports.reserve(ed->NumberOfFunctions);
    for (uint32_t i = 0; i < ed->NumberOfFunctions; ++i) {
        if (funcs_off + (i + 1) * 4 > buf.size()) break;
        uint32_t frva = func_rvas[i];
        if (frva == 0) continue;
        PeExportEntry e;
        e.ordinal = static_cast<uint16_t>(ed->Base + i);
        e.name = idx_to_name[i];
        e.is_forwarded = (frva >= exp_rva && frva < exp_rva + exp_sz);
        out_exports.push_back(std::move(e));
    }
    return true;
}

std::vector<SysTargetStatus> query_all_system_targets(const std::wstring& test_root) {
    std::wstring base = resolve_base_dir(test_root);
    std::vector<SysTargetStatus> out;
    for (const auto& t : kTargets) {
        SysTargetStatus st;
        st.id = t.id;
        st.dll_name = narrow_ascii(t.canonical);
        st.orig_name = narrow_ascii(t.orig_name);
        st.role_desc = t.role_desc;
        st.intercept_syms = t.primary_sym;
        if (t.secondary_sym && t.secondary_sym[0]) {
            st.intercept_syms += ", ";
            st.intercept_syms += t.secondary_sym;
        }
        std::wstring full = base + L"\\" + t.canonical;
        std::wstring orig = base + L"\\" + t.orig_name;
        st.full_path = wide_to_utf8(full);
        st.exists = (GetFileAttributesW(full.c_str()) != INVALID_FILE_ATTRIBUTES);
        st.backup_exists = (GetFileAttributesW(orig.c_str()) != INVALID_FILE_ATTRIBUTES);
        if (st.exists) {
            std::vector<PeExportEntry> exps;
            std::wstring err;
            if (inspect_pe_exports(full, exps, st.is_pe64, err)) {
                st.export_count = exps.size();
            }
        }
        out.push_back(std::move(st));
    }
    return out;
}

int inspect_system_binary(const std::wstring& target, const std::wstring& test_root, std::string* out_summary) {
    if (is_forbidden_target(target)) {
        std::string msg = "REFUSED: boot-critical KnownDll (" + wide_to_utf8(target) + ") must never be replaced.";
        if (out_summary) *out_summary = msg;
        std::fprintf(stderr, "[StarContext] %s\n", msg.c_str());
        return 2;
    }
    TargetSpec spec{};
    if (!resolve_target_spec(target, spec)) {
        std::string msg = "Unsupported target. Supported: windows.ui.fileexplorer, explorerframe, shell32, uxtheme";
        if (out_summary) *out_summary = msg;
        std::fprintf(stderr, "[StarContext] %s\n", msg.c_str());
        return 2;
    }

    std::wstring base = resolve_base_dir(test_root);
    std::wstring full = base + L"\\" + spec.canonical;
    auto ci = query_code_integrity_status();

    std::vector<PeExportEntry> exps;
    bool is64 = false;
    std::wstring err;
    if (!inspect_pe_exports(full, exps, is64, err)) {
        std::string msg = "PE export audit failed for " + narrow_ascii(spec.canonical) + ": " + wide_to_utf8(err);
        if (out_summary) *out_summary = msg;
        std::fprintf(stderr, "[StarContext] %s\n", msg.c_str());
        return 1;
    }

    size_t named = 0, ord_only = 0, fwd = 0;
    bool has_primary = false, has_secondary = false;
    for (const auto& e : exps) {
        if (!e.name.empty()) {
            ++named;
            if (e.name == spec.primary_sym) has_primary = true;
            if (spec.secondary_sym[0] && e.name == spec.secondary_sym) has_secondary = true;
        } else {
            ++ord_only;
        }
        if (e.is_forwarded) ++fwd;
    }

    std::printf("[StarContext Context-Menu System File Inspector]\n");
    std::printf("  Target         : %s (%s)\n", wide_to_utf8(full).c_str(), spec.role_desc);
    std::printf("  Backup Name    : %s\n", narrow_ascii(spec.orig_name).c_str());
    std::printf("  PE Format      : %s\n", is64 ? "PE32+ (x64)" : "PE32 (x86)");
    std::printf("  Export Table   : %zu total (%zu named, %zu ordinal-only, %zu forwarded)\n",
                exps.size(), named, ord_only, fwd);
    std::printf("  Intercept Sym  : %s (%s)%s%s\n",
                spec.primary_sym, has_primary ? "FOUND" : "not present",
                spec.secondary_sym[0] ? ", " : "",
                spec.secondary_sym[0] ? (std::string(spec.secondary_sym) + (has_secondary ? " (FOUND)" : " (not present)")).c_str() : "");
    std::printf("  Code Integrity : queried=%s  CI=%s  TestSigning=%s  HVCI=%s (0x%08x)\n",
                ci.queried ? "yes" : "no (XP/legacy)",
                ci.ci_enabled ? "ON" : "OFF",
                ci.test_signing ? "ON" : "OFF",
                ci.hvci_umci ? "ON" : "OFF",
                ci.raw_options);

    if (out_summary) {
        char buf[256];
        std::snprintf(buf, sizeof(buf), "Inspected %s (%s): %zu exports (%zu named, %zu ordinal-only) | CI=%s",
                      narrow_ascii(spec.canonical).c_str(), is64 ? "x64" : "x86",
                      exps.size(), named, ord_only, ci.ci_enabled ? "ON" : "OFF");
        *out_summary = buf;
    }
    return 0;
}

int generate_system_proxy_def(const std::wstring& target, const std::wstring& out_dir,
                              const std::wstring& test_root, std::string* out_summary) {
    if (is_forbidden_target(target)) {
        if (out_summary) *out_summary = "REFUSED: boot-critical KnownDll cannot be proxied.";
        return 2;
    }
    TargetSpec spec{};
    if (!resolve_target_spec(target, spec)) {
        if (out_summary) *out_summary = "Unsupported target (use: windows.ui.fileexplorer, explorerframe, shell32, uxtheme).";
        return 2;
    }

    std::wstring base = resolve_base_dir(test_root);
    std::wstring full = base + L"\\" + spec.canonical;
    std::vector<PeExportEntry> exps;
    bool is64 = false;
    std::wstring err;
    if (!inspect_pe_exports(full, exps, is64, err)) {
        if (out_summary) *out_summary = "PE parse failed: " + wide_to_utf8(err);
        std::fprintf(stderr, "[StarContext] PE export parse failed: %s\n", wide_to_utf8(err).c_str());
        return 1;
    }

    CreateDirectoryW(out_dir.c_str(), nullptr);

    std::string orig_mod = narrow_ascii(spec.orig_name);
    if (orig_mod.size() > 4 && orig_mod.substr(orig_mod.size() - 4) == ".dll") {
        orig_mod.resize(orig_mod.size() - 4);
    }

    std::string def;
    def += "; Auto-generated by StarContext v" STARCONTEXT_VERSION_STR " for exact host build exports\n";
    def += "; Host DLL : " + wide_to_utf8(full) + (is64 ? " (PE32+ x64)\n" : " (PE32 x86)\n");
    def += "; Role     : " + std::string(spec.role_desc) + "\n";
    def += "; Forwarder: " + orig_mod + ".dll (" + std::to_string(exps.size()) + " exports preserved 1:1)\n";
    def += "LIBRARY \"" + narrow_ascii(spec.canonical) + "\"\n";
    def += "EXPORTS\n";

    char line[512];
    for (const auto& e : exps) {
        bool is_hook = (!e.name.empty() &&
                        (e.name == spec.primary_sym || (spec.secondary_sym[0] && e.name == spec.secondary_sym)));
        if (!e.name.empty()) {
            if (is_hook) {
                std::snprintf(line, sizeof(line), "  %s = StarCtxProxy_%s @%u\n", e.name.c_str(), e.name.c_str(), e.ordinal);
            } else {
                std::snprintf(line, sizeof(line), "  %s = %s.%s @%u\n", e.name.c_str(), orig_mod.c_str(), e.name.c_str(), e.ordinal);
            }
        } else {
            std::snprintf(line, sizeof(line), "  __starctx_ord_%u = %s.#%u @%u NONAME\n", e.ordinal, orig_mod.c_str(), e.ordinal, e.ordinal);
        }
        def += line;
    }

    std::wstring def_path = out_dir + L"\\" + spec.canonical + L".proxy.def";
    if (!write_text_file(def_path, def)) {
        if (out_summary) *out_summary = "Failed writing " + wide_to_utf8(def_path);
        return 1;
    }

    std::string hook_dll = is64 ? "StarContextHook64.dll" : "StarContextHook32.dll";
    std::string stub;
    stub += "// Auto-generated StarContext v" STARCONTEXT_VERSION_STR " Build-Exact Context-Menu System Proxy\n";
    stub += "// Target: " + narrow_ascii(spec.canonical) + " (" + std::string(spec.role_desc) + ")\n";
    stub += "#include <windows.h>\n#include <shlobj.h>\n\n";
    stub += "static HMODULE starctx_load_orig() {\n";
    stub += "    static HMODULE h = LoadLibraryW(L\"" + narrow_ascii(spec.orig_name) + "\");\n";
    stub += "    return h;\n}\n\n";
    stub += "static void starctx_bootstrap_hook() {\n";
    stub += "    static LONG once = 0;\n";
    stub += "    if (InterlockedCompareExchange(&once, 1, 0) != 0) return;\n";
    stub += "    HMODULE hh = LoadLibraryW(L\"" + hook_dll + "\");\n";
    stub += "    if (!hh) hh = LoadLibraryW(L\"StarContextHookXP.dll\");\n";
    stub += "    if (hh) {\n";
    stub += "        auto fn = reinterpret_cast<BOOL(__stdcall*)(unsigned int)>(GetProcAddress(hh, \"StarContext_InstallHook\"));\n";
    stub += "        if (fn) fn(0x0Fu);\n";
    stub += "    }\n}\n\n";

    if (std::strcmp(spec.primary_sym, "DllGetClassObject") == 0) {
        stub += "extern \"C\" HRESULT WINAPI StarCtxProxy_DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppv) {\n";
        stub += "    starctx_bootstrap_hook();\n";
        stub += "    HMODULE ho = starctx_load_orig();\n";
        stub += "    auto fn = ho ? reinterpret_cast<HRESULT(WINAPI*)(REFCLSID,REFIID,void**)>(GetProcAddress(ho, \"DllGetClassObject\")) : nullptr;\n";
        stub += "    return fn ? fn(rclsid, riid, ppv) : CLASS_E_CLASSNOTAVAILABLE;\n";
        stub += "}\n";
    } else if (std::strcmp(spec.primary_sym, "CDefFolderMenu_Create2") == 0) {
        stub += "extern \"C\" HRESULT WINAPI StarCtxProxy_CDefFolderMenu_Create2(\n";
        stub += "    PCIDLIST_ABSOLUTE pidlFolder, HWND hwnd, UINT cidl, PCUITEMID_CHILD_ARRAY apidl,\n";
        stub += "    IShellFolder* psf, LPFNDFMCALLBACK pfn, UINT nKeys, const HKEY* ahkeys, IContextMenu** ppcm) {\n";
        stub += "    starctx_bootstrap_hook();\n";
        stub += "    HMODULE ho = starctx_load_orig();\n";
        stub += "    using Fn = HRESULT(WINAPI*)(PCIDLIST_ABSOLUTE,HWND,UINT,PCUITEMID_CHILD_ARRAY,IShellFolder*,LPFNDFMCALLBACK,UINT,const HKEY*,IContextMenu**);\n";
        stub += "    auto fn = ho ? reinterpret_cast<Fn>(GetProcAddress(ho, \"CDefFolderMenu_Create2\")) : nullptr;\n";
        stub += "    return fn ? fn(pidlFolder, hwnd, cidl, apidl, psf, pfn, nKeys, ahkeys, ppcm) : E_FAIL;\n";
        stub += "}\n";
    } else {
        stub += "extern \"C\" HRESULT WINAPI StarCtxProxy_DrawThemeBackground(HANDLE hTheme, HDC hdc, int iPartId, int iStateId, LPCRECT pRect, LPCRECT pClip) {\n";
        stub += "    starctx_bootstrap_hook();\n";
        stub += "    HMODULE ho = starctx_load_orig();\n";
        stub += "    using Fn = HRESULT(WINAPI*)(HANDLE,HDC,int,int,LPCRECT,LPCRECT);\n";
        stub += "    auto fn = ho ? reinterpret_cast<Fn>(GetProcAddress(ho, \"DrawThemeBackground\")) : nullptr;\n";
        stub += "    return fn ? fn(hTheme, hdc, iPartId, iStateId, pRect, pClip) : E_FAIL;\n";
        stub += "}\n";
    }

    std::wstring stub_path = out_dir + L"\\" + spec.canonical + L".proxy.cpp";
    write_text_file(stub_path, stub);

    std::printf("[StarContext] Generated build-exact proxy definition (%zu exports preserved):\n", exps.size());
    std::printf("  DEF  : %s\n", wide_to_utf8(def_path).c_str());
    std::printf("  Stub : %s\n", wide_to_utf8(stub_path).c_str());
    if (out_summary) {
        *out_summary = "Generated " + narrow_ascii(spec.canonical) + ".proxy.def + .proxy.cpp (" +
                       std::to_string(exps.size()) + " exports preserved)";
    }
    return 0;
}

int replace_system_binary(const std::wstring& target, const std::wstring& proxy_dll_path,
                          const std::wstring& test_root, bool dry_run, bool force, std::string* out_summary) {
    if (is_forbidden_target(target)) {
        std::string msg = "REFUSED: boot-critical KnownDll (" + wide_to_utf8(target) + ") must never be replaced.";
        if (out_summary) *out_summary = msg;
        std::fprintf(stderr, "[StarContext] %s\n", msg.c_str());
        return 2;
    }
    TargetSpec spec{};
    if (!resolve_target_spec(target, spec)) {
        std::string msg = "Unsupported target (use: windows.ui.fileexplorer, explorerframe, shell32, uxtheme).";
        if (out_summary) *out_summary = msg;
        std::fprintf(stderr, "[StarContext] %s\n", msg.c_str());
        return 2;
    }

    bool is_live_sys = test_root.empty();
    std::wstring base = resolve_base_dir(test_root);
    std::wstring dst_path  = base + L"\\" + spec.canonical;
    std::wstring orig_path = base + L"\\" + spec.orig_name;

    if (GetFileAttributesW(dst_path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        std::string msg = "Target DLL not found: " + wide_to_utf8(dst_path);
        if (out_summary) *out_summary = msg;
        std::fprintf(stderr, "[StarContext] %s\n", msg.c_str());
        return 1;
    }
    if (!dry_run && (proxy_dll_path.empty() || GetFileAttributesW(proxy_dll_path.c_str()) == INVALID_FILE_ATTRIBUTES)) {
        std::string msg = "Compiled proxy DLL missing (" + wide_to_utf8(proxy_dll_path) + "). Pass --proxy-dll=<path> or generate via --generate-proxy-def.";
        if (out_summary) *out_summary = msg;
        std::fprintf(stderr, "[StarContext] %s\n", msg.c_str());
        return 1;
    }

    // Safety Gate 1: Code Integrity / HVCI protection on live System32
    if (is_live_sys) {
        auto ci = query_code_integrity_status();
        if (ci.queried && (ci.hvci_umci || (ci.ci_enabled && !ci.test_signing)) && !force && !dry_run) {
            std::string msg = "SAFETY ABORT: Windows Code Integrity / HVCI is enforced. Use --daemon / --win11-unified on, or pass --force only on a test-signed lab rig.";
            if (out_summary) *out_summary = msg;
            std::fprintf(stderr, "[StarContext] %s\n", msg.c_str());
            return 3;
        }
    }

    // Safety Gate 2: Require Administrator elevation on live System32
    if (is_live_sys && !is_process_elevated() && !dry_run) {
        std::string msg = "Live System32 replacement requires running StarContext as Administrator.";
        if (out_summary) *out_summary = msg;
        std::fprintf(stderr, "[StarContext] %s\n", msg.c_str());
        return 5;
    }

    // Safety Gate 3: Prepare WinRE / Safe Mode Emergency Rollback Script
    std::wstring rollback_cmd = base + L"\\restore-" + spec.canonical + L".cmd";
    std::string cmd_txt =
        "@echo off\r\n"
        "REM StarContext v" STARCONTEXT_VERSION_STR " WinRE / Safe Mode Emergency Rollback Script\r\n"
        "echo Restoring " + narrow_ascii(spec.canonical) + " from " + narrow_ascii(spec.orig_name) + "...\r\n"
        "takeown /F \"" + wide_to_utf8(dst_path) + "\" >nul 2>&1\r\n"
        "icacls \"" + wide_to_utf8(dst_path) + "\" /grant Administrators:F >nul 2>&1\r\n"
        "if exist \"" + wide_to_utf8(orig_path) + "\" (\r\n"
        "  move /Y \"" + wide_to_utf8(dst_path) + "\" \"" + wide_to_utf8(dst_path) + ".starctx.removed\" >nul 2>&1\r\n"
        "  move /Y \"" + wide_to_utf8(orig_path) + "\" \"" + wide_to_utf8(dst_path) + "\"\r\n"
        "  echo Restored stock " + narrow_ascii(spec.canonical) + " OK.\r\n"
        ") else (\r\n"
        "  echo Backup file not found: " + wide_to_utf8(orig_path) + "\r\n"
        ")\r\n";

    if (dry_run) {
        std::printf("[StarContext DRY-RUN] Would replace %s\n  Backup   : %s\n  Rollback : %s\n",
                    wide_to_utf8(dst_path).c_str(), wide_to_utf8(orig_path).c_str(), wide_to_utf8(rollback_cmd).c_str());
        if (out_summary) {
            *out_summary = "DRY-RUN OK: " + narrow_ascii(spec.canonical) + " -> backup " + narrow_ascii(spec.orig_name) + " + WinRE rollback script";
        }
        return 0;
    }

    if (!write_text_file(rollback_cmd, cmd_txt)) {
        if (out_summary) *out_summary = "Failed to write WinRE rollback script - aborted safely.";
        return 1;
    }

    TrustedInstallerContext ti;
    std::wstring ti_status;
    if (is_live_sys) {
        ti.acquire(ti_status);
        take_ownership_and_grant_admin(dst_path);
    }
    TrustedInstallerContext::ThreadGuard guard(is_live_sys ? &ti : nullptr);

    // Atomic backup: preserve original stock binary once (never overwrite an existing .orig.dll!)
    if (GetFileAttributesW(orig_path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        if (!MoveFileExW(dst_path.c_str(), orig_path.c_str(), MOVEFILE_WRITE_THROUGH)) {
            std::string msg = "Failed to archive stock DLL to " + wide_to_utf8(orig_path);
            if (out_summary) *out_summary = msg;
            std::fprintf(stderr, "[StarContext] %s (err=%lu)\n", msg.c_str(), GetLastError());
            return 1;
        }
    } else {
        DeleteFileW(dst_path.c_str());
    }

    if (!CopyFileW(proxy_dll_path.c_str(), dst_path.c_str(), FALSE)) {
        DWORD err = GetLastError();
        MoveFileExW(orig_path.c_str(), dst_path.c_str(), MOVEFILE_REPLACE_EXISTING);
        std::string msg = "Copy failed (err=" + std::to_string(err) + ") - automatically rolled back to stock DLL.";
        if (out_summary) *out_summary = msg;
        std::fprintf(stderr, "[StarContext] %s\n", msg.c_str());
        return 1;
    }

    std::printf("[StarContext] Replaced %s successfully!\n", wide_to_utf8(dst_path).c_str());
    std::printf("  Stock backup    : %s\n", wide_to_utf8(orig_path).c_str());
    std::printf("  WinRE rollback  : %s\n", wide_to_utf8(rollback_cmd).c_str());
    if (!ti_status.empty()) std::printf("  Privilege       : %s\n", wide_to_utf8(ti_status).c_str());
    if (out_summary) {
        *out_summary = "Replaced " + narrow_ascii(spec.canonical) + " cleanly (backup: " + narrow_ascii(spec.orig_name) + ")";
    }
    return 0;
}

int restore_system_binary(const std::wstring& target, const std::wstring& test_root, std::string* out_summary) {
    TargetSpec spec{};
    if (!resolve_target_spec(target, spec)) {
        if (out_summary) *out_summary = "Unsupported target.";
        return 2;
    }
    bool is_live_sys = test_root.empty();
    std::wstring base = resolve_base_dir(test_root);
    std::wstring dst_path  = base + L"\\" + spec.canonical;
    std::wstring orig_path = base + L"\\" + spec.orig_name;

    if (GetFileAttributesW(orig_path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        std::string msg = "Backup not found: " + narrow_ascii(spec.orig_name) + " (already stock?)";
        if (out_summary) *out_summary = msg;
        std::fprintf(stderr, "[StarContext] %s\n", msg.c_str());
        return 1;
    }

    TrustedInstallerContext ti;
    std::wstring ti_status;
    if (is_live_sys) {
        ti.acquire(ti_status);
        take_ownership_and_grant_admin(dst_path);
    }
    TrustedInstallerContext::ThreadGuard guard(is_live_sys ? &ti : nullptr);

    std::wstring trash = dst_path + L".starctx.old";
    DeleteFileW(trash.c_str());
    MoveFileExW(dst_path.c_str(), trash.c_str(), MOVEFILE_REPLACE_EXISTING);

    if (!MoveFileExW(orig_path.c_str(), dst_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        MoveFileExW(trash.c_str(), dst_path.c_str(), MOVEFILE_REPLACE_EXISTING);
        std::string msg = "Failed to restore " + narrow_ascii(spec.canonical);
        if (out_summary) *out_summary = msg;
        return 1;
    }

    DeleteFileW(trash.c_str());
    DeleteFileW((base + L"\\restore-" + spec.canonical + L".cmd").c_str());
    std::printf("[StarContext] Restored original %s cleanly.\n", wide_to_utf8(dst_path).c_str());
    if (out_summary) *out_summary = "Restored stock " + narrow_ascii(spec.canonical) + " cleanly.";
    return 0;
}

} // namespace starctx
