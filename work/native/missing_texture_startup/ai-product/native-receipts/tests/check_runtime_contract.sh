#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
product=$(cd "$here/.." && pwd)
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
g++ -m32 -std=c++14 -ffreestanding -fno-exceptions -fno-rtti -fno-threadsafe-statics -Wall -Wextra -Werror -Wno-attributes -Wno-unknown-pragmas -Wno-cast-function-type -Wno-misleading-indentation -D_WIN32 -D_MSC_VER=1930 -D_M_IX86 -I"$here/tests/declarations" -I"$product/core" -I"$product/hook-install" -c "$product/native/ai_product_runtime.cpp" -o "$build/ai_product_runtime.o"
echo 'PASS actual ai_product_runtime.cpp x86 declaration-only compilation (NOT MSVC/Windows SDK/link qualification)'
nm -u "$build/ai_product_runtime.o"
