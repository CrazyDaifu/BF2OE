#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
obj="$(mktemp "${TMPDIR:-/tmp}/bf2oe-hook-contract.XXXXXXXX.o")"
trap 'rm -f -- "$obj"' EXIT
"${CXX:-g++}" -m32 -ffreestanding -fshort-wchar -fno-exceptions -fno-rtti \
  -std=c++14 -O2 -Wall -Wextra -Werror -Wno-error=attributes -pedantic -D_WIN32 -D_MSC_VER=1930 -D_M_IX86 \
  -include tests/win32_contract/windows.h -Itests/win32_contract -I../core -I. \
  -c ai_native_hook_install.cpp -o "$obj"
printf '%s\n' 'PASS x86 Win32 installer declaration-shim compile-only (NOT MSVC/Windows SDK/link/runtime validation)'
