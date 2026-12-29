<div align="center">

# StarContext

**by ShternWare** — Drop-in native C++20/Win32 context menu replacement with a visual GUI Studio, working across **any local Windows shell** (`StarDesktop`, `ModernShell`, `Cairo`, custom `Winlogon\Shell`), `explorer.exe`, Open/Save file dialogs, and third-party file managers — from **Windows XP SP3 (32-bit) through Windows 11 (x64 & x86)**.

![Version](https://img.shields.io/badge/version-0.2.0-22c55e?style=flat-square)
![Platform](https://img.shields.io/badge/Windows-XP%20SP3%20%E2%80%93%20Win11%20(x64%20%2F%20x86)-0ea5e9?style=flat-square)
![Language](https://img.shields.io/badge/C%2B%2B20-Win32%20Native-6366f1?style=flat-square)
![Dependencies](https://img.shields.io/badge/runtime%20deps-zero-10b981?style=flat-square)
![Local Shell](https://img.shields.io/badge/Local%20Shell-Explorer%20%2B%20Custom%20Shells%20%2B%20SDK-f59e0b?style=flat-square)

<br />

![StarContext Studio v0.2.0 — UX Tweaks, Auto-Copy on Highlight & 32-Bit/XP Architecture Matrix](screenshots/ux-tweaks-xp.png)

*StarContext Studio v0.2.0 showcasing **Auto-Copy File Path on Highlight** (with Smart Clipboard Guard & `PATH COPIED` header badge), power UX tweaks, and native **x64 / x86 / Windows XP SP3 (5.01)** architecture support.*

</div>

---

## What's New in v0.2.0

- **UX Tweaks & Auto-Copy File Path on Highlight (Tab 4):**
  - **Auto-Copy File Path on Highlight (`--auto-copy on`):** Automatically copies the highlighted file path(s) in Explorer, Local Shells, and when opening the popup menu — configurable in **4 formats** (`Windows Path`, `Quoted Path`, `POSIX / WSL`, `Filename Only`) with adjustable debounce dwell (`0ms / 150ms / 250ms / 500ms`).
  - **Smart Clipboard Guard:** Protects your existing clipboard prose/passwords by only auto-replacing empty or filesystem-path clipboards (toggleable).
  - **Click Header to Copy Path (`Ctrl+C`):** Left-click the popup summary header to copy the path (or `Shift+Click` for filename only) with an instant `PATH COPIED` badge.
  - **Middle-Click Runs Shift / Admin Verb:** Middle-click any item to trigger its elevated or Shift-morphed alternate action without holding `Shift`.
  - **Hover-to-Open Submenus (`160ms`), Smart Screen-Edge Strip Flip & Compact / Classic XP Density Mode.**
- **First-Class 32-Bit (x86) & Windows XP SP3 (5.01) Support:**
  - **WoW64 32-Bit Hook Bridge (`--hook-worker`):** On 64-bit Windows, the x64 daemon spawns `StarContext-x86.exe --hook-worker` so 32-bit file managers and 32-bit Open/Save dialogs get the unified menu too.
  - **XP-Adaptive Typography & Dynamic DWM:** Automatically switches to native `Tahoma` / `Courier New` on Windows XP / Server 2003 (and `Segoe UI` / `Consolas` on Vista–Win11) with dynamic `dwmapi.dll` loading and zero Vista+ static imports (`Subsystem 5.01`).
  - **Unified Installer (`MinVersion=5.01sp3`):** Automatically deploys the right binaries for x64 (+ WoW64 32-bit bridge), 32-bit Vista–Win11, or Windows XP SP3.

---

## Why StarContext? (Fixing Windows Context Menu Pain Points)

- **Works on Any Local Shell — Not Just `explorer.exe`:**
  - Automatically detects the active local Windows shell (`HKCU`/`HKLM Winlogon\Shell` and `GetShellWindow()`/`Progman` owner process — e.g., `StarDesktop.exe`, `ModernShell.exe`, `CairoDesktop.exe`, or custom shells).
  - Supports **Open/Save Common File Dialogs** (`IFileDialog` / `#32770` / `SHELLDLL_DefView`) and third-party file managers (`TotalCmd`, `DOpus`, `OneCommander`, `XYplorer`, `FreeCommander`, `Q-Dir`) while safely excluding anti-cheat and protected system processes.
  - Ships a **zero-injection public C SDK** ([`src/sdk/starcontext_api.h`](src/sdk/starcontext_api.h)) + **local shell CLI** (`StarContext.exe --show <path...>`) so custom shells and scripts can invoke the unified menu directly.
- **Eliminates Windows 11's "Show More Options" Split:**
  - Merges legacy `IContextMenu`, static `shell` verbs, Windows 11 MSIX `IExplorerCommand` items, and built-in power tools into one fast, unified popup (with optional non-destructive CLSID toggle `--win11-unified on|off`).
- **Crash-Proof Out-of-Process Rendering & Latency Guard:**
  - Thin zero-dependency `StarContextHook64.dll` / `StarContextHook32.dll` / `StarContextHookXP.dll` forwards intercepted `TrackPopupMenu`/`TrackPopupMenuEx` menus over Named Pipe IPC (`\\.\pipe\StarContext_IPC_v1`) to `StarContext.exe`.
  - Measures per-extension latency and automatically quarantines slow handlers (>120ms budget) into a clean submenu instead of freezing your desktop.
  - **Instant Escape Hatch:** Hold `Ctrl+Alt+Right-Click` at any time to bypass directly to the untouched native Windows menu.
- **Keyboard-First & Power-User Ergonomics:**
  - **Instant Type-to-Filter:** Start typing immediately after right-clicking to fuzzy-search top-level items, submenus, and Shift-morphed verbs.
  - **Live Shift-Key Morphing:** Hold `Shift` while the menu is open to morph verbs in-place (`Open` → `Run as Administrator`, `Delete` → `Permanent Delete`, `Copy Full Path` → `Copy POSIX / WSL Path`, `Open Terminal` → `Admin Terminal`).
  - **Customizable Quick-Action Icon Strip:** Cut, Copy, Paste, Rename, Path, Delete, Props — automatically anchored to the top or bottom edge closest to the cursor.
  - **Zero-Bloat Built-In Micro-Tools:** Copy Windows / POSIX(WSL) path, zero-dependency **SHA-256 / MD5** checksum to clipboard, **Unblock Downloaded File** (`:Zone.Identifier` ADS removal), Git repository auto-detection, and bypassing Windows' 15-file selection limit.

![StarContext Studio v0.2.0 — Menu Designer, Latency Guard & Unified Popup Preview](screenshots/studio-showcase.png)

![StarContext Local Shell & Hook Scope Panel + Shift-Morph Preview](screenshots/local-shell-scope.png)

---

## Quick Usage (Local Shell, CLI & Daemon)

```powershell
# Launch the Visual Studio Configurator GUI
StarContext.exe

# Start the resident Local Shell + Explorer + WoW64 32-bit hook daemon
StarContext.exe --daemon --scope=default

# Enable Auto-Copy File Path on Highlight in POSIX/WSL or Windows format
StarContext.exe --daemon --auto-copy on --copy-format=win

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

Custom Windows shells such as **StarDesktop** or **ModernShell** can link or `LoadLibrary` `StarContextHook64.dll` / `StarContextHook32.dll` / `StarContextHookXP.dll` and call the exported C API directly ([`src/sdk/starcontext_api.h`](src/sdk/starcontext_api.h)):

```c
#include "starcontext_api.h"

const wchar_t* files[] = { L"C:\\Users\\Dev\\report.pdf" };
StarContext_ShowForPathsW(hwndMain, files, 1, pt.x, pt.y, STARCTX_SHOW_DEFAULT);

// Or drop-in replace TrackPopupMenuEx directly:
StarContext_TrackPopupMenuEx(hMenu, TPM_RETURNCMD, pt.x, pt.y, hwndMain, NULL);
```

---

## Zero-Dependency Targets

| Target | Binaries | Compatibility & Audits |
|---|---|---|
| **Windows x64** | `StarContext.exe` + `StarContextHook64.dll` | Vista – Win11 x64, zero MinGW runtime DLLs + WoW64 32-bit hook bridge |
| **Windows x86 (32-bit)** | `StarContext-x86.exe` + `StarContextHook32.dll` | Vista – Win11 32-bit & WoW64 32-bit apps/file dialogs, zero runtime deps |
| **Windows XP SP3+** | `StarContext-xp.exe` + `StarContextHookXP.dll` | Subsystem `5.01`, `Tahoma`/`Courier New` fallback, dynamic `dwmapi.dll`, zero Vista+ static imports |

---

## Building from Source

```bash
# Linux (builds native unit tests + cross-compiles Win64, Win32 & WinXP SP3 + PE audits + Wine self-test)
./scripts/build-mingw.sh
```

---

## License

MIT License — © ShternWare / testednation
