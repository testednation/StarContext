#pragma once

#define STARCONTEXT_VERSION_MAJOR 0
#define STARCONTEXT_VERSION_MINOR 3
#define STARCONTEXT_VERSION_PATCH 0
#define STARCONTEXT_VERSION_STR   "0.3.0"
#define STARCONTEXT_VERSION_WSTR  L"0.3.0"

#define STARCONTEXT_APP_NAME      "StarContext"
#define STARCONTEXT_APP_WNAME     L"StarContext"
#define STARCONTEXT_PUBLISHER     "ShternWare"
#define STARCONTEXT_WPUBLISHER    L"ShternWare"

#define STARCONTEXT_PIPE_NAME     L"\\\\.\\pipe\\StarContext_IPC_v1"
#define STARCONTEXT_MUTEX_NAME    L"Local\\StarContext_Daemon_Singleton_v1"
#define STARCONTEXT_EVENT_SHUTDOWN L"Local\\StarContext_Daemon_Shutdown_v1"

// Hook scope bitmask flags
enum StarContextScopeFlags : unsigned {
    SC_SCOPE_EXPLORER        = 1u << 0, // explorer.exe (Desktop, Explorer, Taskbar)
    SC_SCOPE_LOCAL_SHELL     = 1u << 1, // Active Winlogon\Shell & GetShellWindow() (e.g. StarDesktop, ModernShell, Cairo)
    SC_SCOPE_FILE_DIALOGS    = 1u << 2, // Open/Save common file dialogs (IFileDialog / GetOpenFileName / DefView)
    SC_SCOPE_THIRD_PARTY_FM  = 1u << 3, // Third-party file managers (Directory Opus, TotalCmd, OneCommander, XYplorer, QTTabBar)
    SC_SCOPE_ALL_SHELL_MENUS = 1u << 4, // Any process invoking TrackPopupMenu(Ex) on shell views or allowlisted apps
    SC_SCOPE_DEFAULT         = SC_SCOPE_EXPLORER | SC_SCOPE_LOCAL_SHELL | SC_SCOPE_FILE_DIALOGS | SC_SCOPE_THIRD_PARTY_FM,
};
