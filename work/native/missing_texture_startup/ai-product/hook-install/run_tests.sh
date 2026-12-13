#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
bin="$(mktemp "${TMPDIR:-/tmp}/bf2oe-hook-tests.XXXXXXXX")"
trap 'rm -f -- "$bin"' EXIT
"${CXX:-g++}" -std=c++14 -O2 -Wall -Wextra -Werror -pedantic test_hook_transaction.cpp -o "$bin"
"$bin"
"${CXX:-g++}" -std=c++14 -O1 -g -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer test_hook_transaction.cpp -o "$bin"
ASAN_OPTIONS=detect_leaks=0 "$bin"
python3 test_stamp_final_build.py
python3 test_integrate_final_build.py
