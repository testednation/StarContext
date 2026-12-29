#pragma once
/*
 * StarContext Public Drop-In Local Shell SDK (C ABI)
 *
 * Allows any custom/local Windows shell (StarDesktop, ModernShell, Cairo,
 * Open-Shell, third-party file managers, or standalone utilities) to invoke
 * the unified StarContext menu directly—without requiring DLL injection.
 */

#ifdef _WIN32
#include <windows.h>
#ifdef STARCONTEXT_HOOK_EXPORTS
#define STARCTX_API __declspec(dllexport)
#else
#define STARCTX_API __declspec(dllimport)
#endif
#else
#define STARCTX_API
typedef void* HWND;
typedef void* HMENU;
typedef unsigned int UINT;
typedef int BOOL;
struct TPMPARAMS;
typedef TPMPARAMS* LPTPMPARAMS;
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define STARCTX_SHOW_DEFAULT         0x00000000u
#define STARCTX_SHOW_SHIFT_EXTENDED  0x00000001u
#define STARCTX_SHOW_BACKGROUND      0x00000002u
#define STARCTX_SHOW_DESKTOP         0x00000004u
#define STARCTX_SHOW_TASKBAR         0x00000008u
#define STARCTX_SHOW_NO_NATIVE_FALLBACK 0x00000010u

// Directly display the unified StarContext menu for one or more filesystem paths.
// Returns non-zero if a command was invoked, 0 if dismissed, -1 on error.
STARCTX_API int __stdcall StarContext_ShowForPathsW(
    HWND owner,
    const wchar_t* const* paths,
    int pathCount,
    int screenX,
    int screenY,
    unsigned int flags);

// Directly display the unified StarContext menu for a directory background or desktop.
STARCTX_API int __stdcall StarContext_ShowForBackgroundW(
    HWND owner,
    const wchar_t* dirPath,
    int screenX,
    int screenY,
    unsigned int flags);

// Drop-in replacement for Win32 TrackPopupMenuEx.
// Renders any HMENU via StarContext's out-of-process high-DPI popup when the
// daemon is active, falling back seamlessly to user32!TrackPopupMenuEx otherwise.
STARCTX_API BOOL __stdcall StarContext_TrackPopupMenuEx(
    HMENU hMenu,
    UINT uFlags,
    int x,
    int y,
    HWND hwnd,
    LPTPMPARAMS lptpm);

// Install / remove the local-shell & file-dialog bootstrap hook.
// scopeFlags uses SC_SCOPE_* flags from version.h.
STARCTX_API BOOL __stdcall StarContext_InstallHook(unsigned int scopeFlags);
STARCTX_API BOOL __stdcall StarContext_UninstallHook(void);

// Returns true if the current process is allowed to be hooked under current scope/config.
STARCTX_API BOOL __stdcall StarContext_IsProcessEligible(void);

// Returns the measured latency (in milliseconds) of the last menu popup invocation.
STARCTX_API unsigned int __stdcall StarContext_GetLastLatencyMs(void);

#ifdef __cplusplus
}
#endif
