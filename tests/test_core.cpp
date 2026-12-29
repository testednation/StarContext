#include "../src/common/config.h"
#include "../src/common/hash.h"
#include "../src/common/ipc_protocol.h"
#include "../src/common/menu_model.h"
#include "../src/common/shell_profiler.h"
#include "../src/common/version.h"

#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

namespace {
int g_pass = 0;
int g_fail = 0;

void expect(bool cond, const char* msg) {
    if (cond) {
        std::printf("  [PASS] %s\n", msg);
        ++g_pass;
    } else {
        std::printf("  [FAIL] %s\n", msg);
        ++g_fail;
    }
}
} // namespace

int main() {
    std::printf("StarContext v%s Core Unit Tests\n", STARCONTEXT_VERSION_STR);

    // 1. Local shell & non-Explorer process eligibility
    {
        auto cfg = starctx::Config::make_default();
        expect(cfg.is_process_eligible("C:\\Windows\\explorer.exe", "explorer.exe", false),
               "explorer.exe eligible under default scope");
        expect(cfg.is_process_eligible("C:\\Program Files\\StarDesktop\\StarDesktop.exe", "StarDesktop.exe", false),
               "StarDesktop.exe local shell eligible");
        expect(cfg.is_process_eligible("D:\\CustomShell\\MyLocalShell.exe", "MyLocalShell.exe", false),
               "Arbitrary Winlogon\\Shell custom executable dynamically eligible");
        expect(cfg.is_process_eligible("C:\\Tools\\TotalCmd64.exe", "explorer.exe", false),
               "Third-party file manager (TotalCmd64.exe) eligible");
        expect(cfg.is_process_eligible("C:\\Windows\\notepad.exe", "explorer.exe", true),
               "Arbitrary app hosting Open/Save file dialog eligible");
        expect(!cfg.is_process_eligible("C:\\Windows\\notepad.exe", "explorer.exe", false),
               "Unrelated non-shell app ignored when not hosting a file dialog");
        expect(!cfg.is_process_eligible("C:\\Games\\EasyAntiCheat.exe", "explorer.exe", true),
               "Denylisted anti-cheat process always excluded");

        // Local-shell-only scope (Explorer explicitly disabled!)
        cfg.hook_scope = SC_SCOPE_LOCAL_SHELL;
        expect(!cfg.is_process_eligible("C:\\Windows\\explorer.exe", "StarDesktop.exe", false),
               "explorer.exe skipped when scope is local-shell only and StarDesktop is active");
        expect(cfg.is_process_eligible("C:\\Shell\\StarDesktop.exe", "StarDesktop.exe", false),
               "Active local shell stays enabled even with Explorer hook disabled");
    }

    // 2. Glob & template expansion (including POSIX/WSL conversion)
    {
        expect(starctx::glob_match_ci("*.exe;*.msi;*.zip", "C:\\Downloads\\Setup.EXE"),
               "Case-insensitive glob list matches .EXE");
        expect(!starctx::glob_match_ci("*.png;*.jpg", "C:\\Docs\\notes.txt"),
               "Glob list rejects non-matching extension");

        starctx::SelectionContext ctx;
        ctx.paths = {"C:\\Users\\Dev\\My Report.pdf", "C:\\Users\\Dev\\Data.csv"};
        ctx.directory = "C:\\Users\\Dev";
        ctx.host_process = "StarDesktop.exe";
        expect(starctx::expand_template("{posix_path}", ctx) == "/mnt/c/Users/Dev/My Report.pdf",
               "Template expands Windows path to POSIX/WSL /mnt/c/... path");
        expect(starctx::expand_template("{stem}|{ext}|{count}|{shell}", ctx) == "My Report|pdf|2|StarDesktop.exe",
               "Template expands stem, ext, count, and active shell host");
        expect(starctx::expand_template("{paths_quoted}", ctx) ==
                   "\"C:\\Users\\Dev\\My Report.pdf\" \"C:\\Users\\Dev\\Data.csv\"",
               "Template quotes multi-selection paths cleanly");
    }

    // 3. Unified Win11 menu merger, hiding, submenu grouping & latency quarantine
    {
        auto cfg = starctx::Config::make_default();
        starctx::MenuModel model;
        model.context.kind = starctx::ContextKind::File;
        model.context.paths = {"C:\\Downloads\\Installer.exe"};
        model.context.directory = "C:\\Downloads";
        model.context.is_git_repo = true;
        model.context.total_bytes = 2048;

        std::vector<starctx::MenuItem> native;
        starctx::MenuItem m1; m1.id = 1; m1.label = "Open"; m1.is_default = true; m1.latency_ms = 5;
        starctx::MenuItem m2; m2.id = 2; m2.label = "Show more options"; m2.latency_ms = 1;
        starctx::MenuItem m3; m3.id = 3; m3.label = "Include in library"; m3.latency_ms = 4;
        starctx::MenuItem m4; m4.id = 4; m4.label = "Give access to"; m4.latency_ms = 12;
        starctx::MenuItem m5; m5.id = 5; m5.label = "Slow Cloud Sync"; m5.source_extension = "MegaCloud"; m5.latency_ms = 320;
        native = {m1, m2, m3, m4, m5};

        cfg.apply_rules_and_merge(model, native);

        expect(model.pinned_actions.size() == 7, "Quick-action icon strip contains 7 pinned actions");

        bool has_show_more = false, has_include_lib = false, has_unblock = false, has_git = false, has_slow_sub = false;
        for (const auto& it : model.items) {
            if (it.label.find("Show more options") != std::string::npos) has_show_more = true;
            if (it.label.find("Include in library") != std::string::npos) has_include_lib = true;
            if (it.key == "custom.unblock") has_unblock = true;
            if (it.key == "custom.git_status") has_git = true;
            if (it.kind == starctx::ActionKind::Submenu && it.label == "Slow Extensions" && it.children.size() == 1) {
                has_slow_sub = true;
            }
        }
        expect(!has_show_more, "Win11 'Show more options' stripped in unified mode");
        expect(!has_include_lib, "Hidden rule removes 'Include in library'");
        expect(has_unblock, "Extension rule adds 'Unblock Downloaded File' for .exe");
        expect(has_git, "Git-repo rule adds Git Status when inside a Git repository");
        expect(has_slow_sub, "Extension exceeding 120ms budget quarantined into 'Slow Extensions' submenu");

        // Fuzzy type-to-filter across both main & shift-morphed labels and submenus
        auto f1 = starctx::filter_menu_items(model.items, "sha");
        expect(!f1.empty(), "Type-to-filter finds SHA-256 checksum action");
        auto f2 = starctx::filter_menu_items(model.items, "posix");
        expect(!f2.empty(), "Type-to-filter matches Shift-morphed POSIX path label");
        auto f3 = starctx::filter_menu_items(model.items, "Slow Cloud");
        expect(!f3.empty() && f3.front().child_index >= 0, "Type-to-filter searches inside submenus");
    }

    // 4. Config INI serialization & reload round-trip
    {
        auto c1 = starctx::Config::make_default();
        c1.theme_id = "starcontext-obsidian";
        c1.extension_timeout_ms = 95;
        c1.compact_density = true;
        std::string ini = c1.serialize_ini();

        starctx::Config c2;
        expect(c2.load_from_ini_text(ini), "Config loads cleanly from serialized INI");
        expect(c2.theme_id == "starcontext-obsidian" && c2.extension_timeout_ms == 95 && c2.compact_density,
               "Config round-trip preserves theme, timeout budget, and density");
    }

    // 5. IPC wire framing round-trip (Hook DLL <-> GUI Host)
    {
        starctx::IpcPopupRequest req;
        req.host_pid = 4242;
        req.host_process = "C:\\Shell\\StarDesktop.exe";
        req.x = 512;
        req.y = 300;
        req.flags = 0x100;
        req.paths = {"C:\\Test\\a|b.txt"};
        req.menu_items.push_back({101, 0, false, false, true, false, true, "Open & Run | Fast"});

        std::string wire = starctx::serialize_ipc_request(req);
        starctx::IpcPopupRequest decoded;
        expect(starctx::deserialize_ipc_request(wire, decoded), "IPC request deserializes cleanly");
        expect(decoded.host_pid == 4242 && decoded.host_process == "C:\\Shell\\StarDesktop.exe" &&
                   decoded.paths.size() == 1 && decoded.paths[0] == "C:\\Test\\a|b.txt" &&
                   decoded.menu_items.size() == 1 && decoded.menu_items[0].label == "Open & Run | Fast",
               "IPC escaping preserves pipe characters and menu item metadata");

        starctx::IpcPopupResponse res{true, true, 101, 7};
        starctx::IpcPopupResponse rdec;
        expect(starctx::deserialize_ipc_response(starctx::serialize_ipc_response(res), rdec) &&
                   rdec.handled && rdec.invoke_native_id && rdec.selected_cmd_id == 101 && rdec.elapsed_ms == 7,
               "IPC response round-trip matches exactly");
    }

    // 6. Zero-dependency SHA-256 & MD5 standard vectors
    {
        expect(starctx::Sha256::hash_bytes("", 0) ==
                   "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
               "SHA-256 empty string matches FIPS 180-4");
        expect(starctx::Sha256::hash_bytes("abc", 3) ==
                   "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
               "SHA-256 'abc' matches FIPS 180-4");
        expect(starctx::Md5::hash_bytes("", 0) == "d41d8cd98f00b204e9800998ecf8427e",
               "MD5 empty string matches RFC 1321");
        expect(starctx::Md5::hash_bytes("abc", 3) == "900150983cd24fb0d6963f7d28e17f72",
               "MD5 'abc' matches RFC 1321");
    }

    // 7. ShellProfiler ranking
    {
        starctx::ShellProfiler prof;
        prof.record("FastExt", "{1}", "fast.dll", "*", 8);
        prof.record("SlowExt", "{2}", "slow.dll", "*", 340);
        prof.record("FastExt", "{1}", "fast.dll", "*", 12);
        auto sorted = prof.sorted_by_latency();
        expect(sorted.size() == 2 && sorted[0].name == "SlowExt" && sorted[1].peak_ms == 12 &&
                   prof.count_slow(120) == 1,
               "ShellProfiler aggregates peak latency and ranks slow handlers first");
    }

    // 8. v0.2.0 UX Tweaks: Auto-Copy on Highlight, Smart Clipboard Guard & INI persistence
    {
        starctx::SelectionContext sc;
        sc.paths = {"C:\\Users\\Dev\\My Build.iso", "D:\\Data\\notes.txt"};
        sc.directory = "C:\\Users\\Dev";
        expect(starctx::format_auto_copy_paths(sc, starctx::AutoCopyFormat::WindowsPath) ==
                   "C:\\Users\\Dev\\My Build.iso\r\nD:\\Data\\notes.txt",
               "Auto-Copy WindowsPath joins multi-selection with CRLF");
        expect(starctx::format_auto_copy_paths(sc, starctx::AutoCopyFormat::QuotedPath) ==
                   "\"C:\\Users\\Dev\\My Build.iso\"\r\n\"D:\\Data\\notes.txt\"",
               "Auto-Copy QuotedPath quotes each highlighted path");
        expect(starctx::format_auto_copy_paths(sc, starctx::AutoCopyFormat::PosixPath) ==
                   "/mnt/c/Users/Dev/My Build.iso\r\n/mnt/d/Data/notes.txt",
               "Auto-Copy PosixPath converts each drive path to /mnt/<drv>/...");
        expect(starctx::format_auto_copy_paths(sc, starctx::AutoCopyFormat::FilenameOnly) ==
                   "My Build.iso\r\nnotes.txt",
               "Auto-Copy FilenameOnly extracts basenames cleanly");

        expect(starctx::looks_like_filesystem_path(""),
               "Smart Clipboard Guard allows overwriting empty clipboard");
        expect(starctx::looks_like_filesystem_path("C:\\Program Files\\StarContext\\StarContext.exe"),
               "Smart Clipboard Guard recognizes Windows drive path");
        expect(starctx::looks_like_filesystem_path("\\\\nas01\\share\\archive.zip"),
               "Smart Clipboard Guard recognizes UNC network path");
        expect(starctx::looks_like_filesystem_path("/mnt/c/Users/Dev/file.txt"),
               "Smart Clipboard Guard recognizes POSIX/WSL path");
        expect(!starctx::looks_like_filesystem_path("Dear team, please review Q4 numbers!"),
               "Smart Clipboard Guard protects non-path user clipboard prose");

        auto c1 = starctx::Config::make_default();
        c1.auto_copy_on_highlight = true;
        c1.auto_copy_format = starctx::AutoCopyFormat::PosixPath;
        c1.auto_copy_dwell_ms = 150;
        c1.auto_copy_preserve_non_paths = false;
        c1.middle_click_runs_shift_verb = false;
        c1.enable_wow64_32bit_bridge = true;
        std::string ini = c1.serialize_ini();
        starctx::Config c2;
        expect(c2.load_from_ini_text(ini) && c2.auto_copy_on_highlight &&
                   c2.auto_copy_format == starctx::AutoCopyFormat::PosixPath &&
                   c2.auto_copy_dwell_ms == 150 && !c2.auto_copy_preserve_non_paths &&
                   !c2.middle_click_runs_shift_verb && c2.enable_wow64_32bit_bridge,
               "Config INI round-trip preserves all v0.2.0 UX tweak & WoW64 settings");
    }

    std::printf("\nResult: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
