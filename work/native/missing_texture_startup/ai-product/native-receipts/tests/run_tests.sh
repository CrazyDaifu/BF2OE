#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
product=$(cd "$here/.." && pwd)
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
mkdir -p "$build/native-receipts/tests" "$build/core"
cp "$here"/ai_native_receipts.{hpp,cpp} "$build/native-receipts/"
cp "$here/tests/test_receipts.cpp" "$build/native-receipts/tests/"
cp "$product/core/ai_session_abi.hpp" "$build/core/"
g++ -std=c++14 -O2 -fno-pie -no-pie -Wall -Wextra -Werror -Wno-attributes -Wno-cast-function-type -I"$here/tests/declarations" -I"$build/core" "$build/native-receipts/tests/test_receipts.cpp" -o "$build/test_receipts"
"$build/test_receipts"
"$build/test_receipts" init-false
for mode in active-cleanup still-loaded query-unknown release-failed foreign-release foreign-init; do
    set +e
    "$build/test_receipts" "$mode"
    code=$?
    set -e
    test "$code" = 97
    echo "PASS $mode reached nonreturning hard fault (97)"
done
g++ -m32 -std=c++14 -ffreestanding -fno-exceptions -fno-rtti -fno-threadsafe-statics -Wall -Wextra -Werror -Wno-attributes -Wno-cast-function-type -D_MSC_VER=1930 -D_M_IX86 -I"$here/tests/declarations" -I"$build/core" -c "$build/native-receipts/ai_native_receipts.cpp" -o "$build/receipt.o"
echo 'PASS x86 declaration-only compile (not MSVC/Windows SDK)'
