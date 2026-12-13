#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
obj="$(mktemp "${TMPDIR:-/tmp}/ail2-win32-contract.XXXXXXXX.o")"
trap 'rm -f -- "$obj"' EXIT
"${CXX:-g++}" -m32 -ffreestanding -fshort-wchar -fno-exceptions -fno-rtti \
  -std=c++11 -O2 -Wall -Wextra -Werror -pedantic -D_WIN32 \
  -I. -Itests/win32_contract -c tests/compile_win32_contract.cpp -o "$obj"
printf '%s\n' 'PASS x86 declaration-shim compile-only contract (NOT Windows SDK/MSVC/link/runtime qualification)'
