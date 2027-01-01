#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

VERSION="$(tr -d ' \t\r\n' < VERSION)"
mkdir -p build bin dist

echo "=== [1/5] Building & running native Linux C++20 unit tests ==="
g++ -std=c++20 -O2 -Wall -Wextra \
    tests/test_core.cpp src/common/menu_model.cpp src/common/config.cpp \
    -o build/test_core
./build/test_core

audit_zero_dep() {
    local objdump_bin="$1"
    local pe="$2"
    local leaf
    leaf="$(basename "$pe")"
    if "$objdump_bin" -p "$pe" | grep -Eiq 'libgcc_s|libstdc\+\+|libwinpthread'; then
        echo "ERROR: MinGW runtime DLL leak in $leaf" >&2
        "$objdump_bin" -p "$pe" | grep -i 'DLL Name:' >&2
        exit 1
    fi
    echo "  [Zero-Dep PASS] $leaf"
}

audit_xp_pe() {
    local objdump_bin="$1"
    local pe="$2"
    audit_zero_dep "$objdump_bin" "$pe"
    local leaf
    leaf="$(basename "$pe")"
    local dump
    dump="$("$objdump_bin" -p "$pe")"
    if ! grep -q 'MajorSubsystemVersion[[:space:]]*5' <<< "$dump"; then
        echo "ERROR: XP PE subsystem version not 5.01 in $leaf" >&2
        exit 1
    fi
    for pat in 'bcrypt\.dll' 'dwmapi\.dll' 'api-ms-win' 'GetTickCount64' 'SHGetKnownFolderPath' 'GetDpiForWindow' 'InitOnceExecuteOnce'; do
        if grep -Eiq "$pat" <<< "$dump"; then
            echo "ERROR: XP forbidden static import ($pat) detected in $leaf" >&2
            exit 1
        fi
    done
    echo "  [XP SP3 Audit PASS] $leaf"
}

COMMON_SRCS=(
    src/common/menu_model.cpp
    src/common/config.cpp
)

APP_SRCS=(
    src/app/main.cpp
    src/app/themes.cpp
    src/app/shell_enum.cpp
    src/app/builtin_actions.cpp
    src/app/popup_window.cpp
    src/app/studio_window.cpp
    src/app/sys_replace.cpp
    src/app/trusted_installer.cpp
    "${COMMON_SRCS[@]}"
)

HOOK_SRCS=(
    src/hook/hook_dll.cpp
    "${COMMON_SRCS[@]}"
)

WIN_LIBS=(-lgdi32 -luser32 -lshell32 -lole32 -loleaut32 -luuid -ladvapi32 -lshlwapi -lcomctl32)
STATIC_TAIL=(-Wl,-Bstatic -lstdc++ -lpthread -Wl,-Bdynamic)

build_target() {
    local tag="$1"
    local prefix="$2"
    local exe_out="$3"
    local dll_out="$4"
    local is_xp="$5"

    local gxx="${prefix}-g++"
    local windres="${prefix}-windres"
    local objdump="${prefix}-objdump"

    echo "=== Building target: $tag ($prefix) ==="
    local flags=(-std=c++20 -O2 -Wall -Wextra -Wno-missing-field-initializers -Wno-cast-function-type -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -static -static-libgcc -static-libstdc++)
    local sub_exe=()
    local sub_dll=()
    if [[ "$is_xp" == "1" ]]; then
        flags+=(-DSTARCONTEXT_XP=1 -D_WIN32_WINNT=0x0501 -DNTDDI_VERSION=0x05010300)
        sub_exe=(-Wl,--subsystem,console:5.01)
        sub_dll=(-Wl,--subsystem,windows:5.01)
    else
        flags+=(-D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A00000D)
        sub_exe=(-Wl,--subsystem,console)
    fi

    local res="build/StarContext_${tag}.res"
    "$windres" -I src/common src/common/StarContext.rc -O coff -o "$res"

    local xp_extra=()
    if [[ "$is_xp" == "1" ]]; then
        xp_extra=(src/common/xp_shims.cpp)
    fi

    "$gxx" "${flags[@]}" "${sub_exe[@]}" "${APP_SRCS[@]}" "${xp_extra[@]}" "$res" -o "bin/$exe_out" "${WIN_LIBS[@]}" "${STATIC_TAIL[@]}"
    "$gxx" -shared -Wl,--kill-at "${flags[@]}" "${sub_dll[@]}" "${HOOK_SRCS[@]}" "${xp_extra[@]}" -o "bin/$dll_out" -luser32 -ladvapi32 -lshlwapi "${STATIC_TAIL[@]}"

    if [[ "$is_xp" == "1" ]]; then
        audit_xp_pe "$objdump" "bin/$exe_out"
        audit_xp_pe "$objdump" "bin/$dll_out"
    else
        audit_zero_dep "$objdump" "bin/$exe_out"
        audit_zero_dep "$objdump" "bin/$dll_out"
    fi
}

echo "=== [2/5] Cross-compiling Windows x64, x86, and XP SP3 binaries ==="
build_target "x64" "x86_64-w64-mingw32" "StarContext.exe"     "StarContextHook64.dll" "0"
build_target "x86" "i686-w64-mingw32"   "StarContext-x86.exe" "StarContextHook32.dll" "0"
build_target "xp"  "i686-w64-mingw32"   "StarContext-xp.exe"  "StarContextHookXP.dll" "1"

echo "=== [3/5] Running Wine runtime self-tests ==="
if command -v wine >/dev/null 2>&1; then
    (cd bin && WINEDEBUG=-all xvfb-run -a wine StarContext.exe --self-test)
fi

echo "=== [4/5] Packaging portable ZIP archives & SHA256SUMS.txt ==="
rm -rf "dist/StarContext-${VERSION}" dist/*.zip dist/SHA256SUMS.txt
STAGE="dist/StarContext-${VERSION}"
mkdir -p "$STAGE/sdk"
cp bin/StarContext.exe bin/StarContextHook64.dll bin/StarContext-x86.exe bin/StarContextHook32.dll bin/StarContext-xp.exe bin/StarContextHookXP.dll "$STAGE/"
cp src/sdk/starcontext_api.h "$STAGE/sdk/"
cp VERSION "$STAGE/"
[[ -f README.md ]] && cp README.md "$STAGE/" || true

(cd dist && zip -qr "StarContext-${VERSION}-portable.zip" "StarContext-${VERSION}")
cp "dist/StarContext-${VERSION}-portable.zip" "dist/StarContext.zip"
cp bin/StarContext.exe "dist/StarContext-${VERSION}-x64.exe"
cp bin/StarContext-x86.exe "dist/StarContext-${VERSION}-x86.exe"
cp bin/StarContext-xp.exe "dist/StarContext-${VERSION}-xp.exe"
(cd dist && sha256sum "StarContext-${VERSION}-portable.zip" "StarContext-${VERSION}-x64.exe" "StarContext-${VERSION}-x86.exe" "StarContext-${VERSION}-xp.exe" > SHA256SUMS.txt)

echo "=== [5/5] Build & Audit Complete ==="
cat dist/SHA256SUMS.txt
