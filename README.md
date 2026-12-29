<div align="center">

# StarContext

**by ShternWare** — Drop-in native C++20/Win32 context menu replacement with a visual GUI Studio, working across **any local Windows shell** (`StarDesktop`, `ModernShell`, `Cairo`, custom `Winlogon\Shell`), `explorer.exe`, Open/Save file dialogs, and third-party file managers — from **Windows XP SP3 through Windows 11**.

![Version](https://img.shields.io/badge/version-0.1.0-22c55e?style=flat-square)
![Platform](https://img.shields.io/badge/Windows-XP%20SP3%20%E2%80%93%20Win11%20(x64%20%2F%20x86)-0ea5e9?style=flat-square)
![Language](https://img.shields.io/badge/C%2B%2B20-Win32%20Native-6366f1?style=flat-square)
![Dependencies](https://img.shields.io/badge/runtime%20deps-zero-10b981?style=flat-square)
![Local Shell](https://img.shields.io/badge/Local%20Shell-Explorer%20%2B%20Custom%20Shells%20%2B%20SDK-f59e0b?style=flat-square)

<br />

![StarContext Studio v0.1.0 — Visual Menu Designer, Latency Guard & Unified Popup Preview](screenshots/studio-showcase.png)

*StarContext Studio v0.1.0 showcasing the Visual Menu Designer, 6 built-in themes, real-time Shell Extension Latency Guard, and pixel-exact live Unified Popup Preview.*

</div>

---

## Why StarContext? (Fixing Windows Context Menu Pain Points)

- **Works on Any Local Shell — Not Just `explorer.exe`:**
  - Automatically detects the active local Windows shell (`HKCU`/`HKLM Winlogon\Shell` and `GetShellWindow()`/`Progman` owner process — e.g., `StarDesktop.exe`, `ModernShell.exe`, `CairoDesktop.exe`, or custom shells).
  - Supports **Open/Save Common File Dialogs** (`IFileDialog` / `#32770` / `SHELLDLL_DefView`) and third-party file managers (`TotalCmd`, `DOpus`, `OneCommander`, `XYplorer`, `FreeCommander`, `Q-Dir`) while safely excluding anti-cheat and protected system processes.
  - Ships a **zero-injection public C SDK** ([`src/sdk/starcontext_api.h`](src/sdk/starcontext_api.h)) + **local shell CLI** (`StarContext.exe --show <path...>`) so custom shells and scripts can invoke the unified menu directly.
- **Eliminates Windows 11's "Show More Options" Split:**
  - Merges legacy `IContextMenu`, static `shell` verbs, Windows 11 MSIX `IExplorerCommand` items, and built-in power tools into one fast, unified popup (with optional non-destructive CLSID toggle `--win11-unified on|off`).
- **Crash-Proof Out-of-Process Rendering & Latency Guard:**
  - Thin zero-dependency `StarContextHook64.dll` / `StarContextHook32.dll` forwards intercepted `TrackPopupMenu`/`TrackPopupMenuEx` menus over Named Pipe IPC (`\\.\pipe\StarContext_IPC_v1`) to `StarContext.exe`.
  - Measures per-extension latency and automatically quarantines slow handlers (>120ms budget) into a clean submenu instead of freezing your desktop.
  - **Instant Escape Hatch:** Hold `Ctrl+Alt+Right-Click` at any time to bypass directly to the untouched native Windows menu.
- **Keyboard-First & Power-User Ergonomics:**
  - **Instant Type-to-Filter:** Start typing immediately after right-clicking to fuzzy-search top-level items, submenus, and Shift-morphed verbs.
  - **Live Shift-Key Morphing:** Hold `Shift` while the menu is open to morph verbs in-place (`Open` → `Run as Administrator`, `Delete` → `Permanent Delete`, `Copy Full Path` → `Copy POSIX / WSL Path`, `Open Terminal` → `Admin Terminal`).
  - **Customizable Quick-Action Icon Strip:** Cut, Copy, Paste, Rename, Copy Path, Delete, Properties — automatically anchored to the top or bottom edge closest to the cursor.
  - **Zero-Bloat Built-In Micro-Tools:** Copy Windows / POSIX(WSL) path, zero-dependency **SHA-256 / MD5** checksum to clipboard, **Unblock Downloaded File** (`:Zone.Identifier` ADS removal), Git repository auto-detection, and bypassing Windows' 15-file selection limit.
- **Visual GUI Studio (No Hand-Editing Config Scripts):**
  - 3-tab interactive Win32 GUI (`Menu Designer & Simulator`, `Extension Latency Profiler`, `Local Shell & Hook Scope`) with 6 curated themes (`Win11 Mica Dark`, `Win11 Mica Light`, `StarContext Obsidian`, `Nord Frost`, `Classic Compact`, `High Contrast AAA`) + `Auto`.

![StarContext Local Shell & Hook Scope Panel + Shift-Morph Preview](screenshots/local-shell-scope.png)

*Tab 3 (`Local Shell & Hook Scope`) with Shift-Key Morphing active in the live popup preview and direct C SDK integration snippet.*

---

## Architecture

```
+-----------------------------------------------------------------------+
| Local Shell / Host Process                                            |
| (StarDesktop.exe | ModernShell.exe | explorer.exe | File Dialogs)     |
|                                                                       |
|  [StarContextHook64/32.dll]  <-- IAT Hook on TrackPopupMenu(Ex)       |
|       or Direct C SDK calls (StarContext_ShowForPathsW)               |
+-----------------------------------+-----------------------------------+
                                    | Named Pipe IPC (\\.\pipe\StarContext_IPC_v1)
                                    v
+-----------------------------------------------------------------------+
| StarContext.exe (Out-of-Process GUI Host + Visual Studio + CLI)       |
|  - Unified Menu Merger & Rule Engine (src/common/config.cpp)          |
|  - Shell Extension Latency Profiler (src/common/shell_profiler.h)     |
|  - Built-in Zero-Dep SHA-256/MD5, Copy Path, Unblock, Terminal        |
|  - Vector-Rendered High-DPI Popup & Visual Studio Configurator        |
+-----------------------------------------------------------------------+
```

---

## Quick Usage (Local Shell, CLI & Daemon)

```powershell
# Launch the Visual Studio Configurator GUI
StarContext.exe

# Start the resident Local Shell + Explorer + File Dialogs hook daemon
StarContext.exe --daemon --scope=default

# Hook ONLY the active local shell + Open/Save file dialogs (skip explorer.exe)
StarContext.exe --daemon --scope=local-shell

# Invoke the unified context menu directly from any local shell, terminal, or hotkey
StarContext.exe --show "C:\Downloads\Setup.exe"
StarContext.exe --background "C:\Projects\MyRepo" --at 640,360

# Inspect the active local shell (Winlogon\Shell, GetShellWindow, running hosts)
StarContext.exe --detect-shell

# Audit registered shell context menu extensions & latency
StarContext.exe --audit

# Toggle Windows 11 single-tier unified menu override
StarContext.exe --win11-unified on
```

### Direct Local Shell Integration (Zero-Injection C ABI)

Custom Windows shells such as **StarDesktop** or **ModernShell** can link or `LoadLibrary` `StarContextHook64.dll` / `StarContextHook32.dll` and call the exported C API directly ([`src/sdk/starcontext_api.h`](src/sdk/starcontext_api.h)):

```c
#include "starcontext_api.h"

const wchar_t* files[] = { L"C:\\Users\\Dev\\report.pdf" };
StarContext_ShowForPathsW(hwndMain, files, 1, pt.x, pt.y, STARCTX_SHOW_DEFAULT);

// Or drop-in replace TrackPopupMenuEx directly:
StarContext_TrackPopupMenuEx(hMenu, TPM_RETURNCMD, pt.x, pt.y, hwndMain, NULL);
```

---

## Building from Source

```bash
# Linux (builds native unit tests + cross-compiles Win64, Win32 & WinXP SP3 + PE audits + Wine self-test)
./scripts/build-mingw.sh
```

### Zero-Dependency Targets
- **`StarContext.exe` + `StarContextHook64.dll`** — Windows 64-bit (`x86_64`), zero MinGW runtime DLL dependencies
- **`StarContext-x86.exe` + `StarContextHook32.dll`** — Windows 32-bit (`i686`), zero MinGW runtime DLL dependencies
- **`StarContext-xp.exe` + `StarContextHookXP.dll`** — Windows XP SP3+ (`i686`, subsystem `5.01`, zero Vista+ static imports; dynamic `dwmapi.dll` loading)

---

## License

MIT License — © ShternWare / testednation
