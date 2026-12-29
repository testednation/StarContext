// Windows XP SP3+ static runtime import thunk:
// Resolves libwinpthread's __imp__GetTickCount64@0 reference dynamically at runtime
// (using kernel32!GetTickCount64 on Vista+ and a monotonic wrap-safe GetTickCount()
// fallback on Windows XP SP3) so StarContext-xp.exe and StarContextHookXP.dll
// contain ZERO Vista+ static PE imports under both Ubuntu MinGW and MSYS2 MinGW32.
#if defined(STARCONTEXT_XP) && (defined(_M_IX86) || defined(__i386__))
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace {

using FnGetTickCount64 = ULONGLONG(WINAPI*)();

ULONGLONG WINAPI starctx_xp_GetTickCount64() {
    static FnGetTickCount64 fn = []() -> FnGetTickCount64 {
        HMODULE h = GetModuleHandleW(L"kernel32.dll");
        return h ? reinterpret_cast<FnGetTickCount64>(reinterpret_cast<void*>(GetProcAddress(h, "GetTickCount64"))) : nullptr;
    }();
    if (fn) return fn();

    static CRITICAL_SECTION cs;
    static LONG cs_init = 0;
    static DWORD last_lo = 0;
    static ULONGLONG high_part = 0;
    if (InterlockedCompareExchange(&cs_init, 1, 0) == 0) {
        InitializeCriticalSection(&cs);
        InterlockedExchange(&cs_init, 2);
    }
    while (InterlockedCompareExchange(&cs_init, 2, 2) != 2) {
        Sleep(0);
    }
    EnterCriticalSection(&cs);
    DWORD now = GetTickCount();
    if (now < last_lo) high_part += (1ULL << 32);
    last_lo = now;
    ULONGLONG result = high_part | static_cast<ULONGLONG>(now);
    LeaveCriticalSection(&cs);
    return result;
}

} // namespace

extern "C" {
__attribute__((used)) void* _imp__GetTickCount64_xp_ptr asm("__imp__GetTickCount64@0") =
    reinterpret_cast<void*>(&starctx_xp_GetTickCount64);
}
#endif
