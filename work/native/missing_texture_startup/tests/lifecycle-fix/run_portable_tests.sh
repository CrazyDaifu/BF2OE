#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
build="$(mktemp -d "${TMPDIR:-/tmp}/ail2-tests.XXXXXXXX")"
trap 'rm -rf -- "$build"' EXIT
flags=(-std=c++11 -O2 -g -Wall -Wextra -Werror -pedantic -pthread)
"${CXX:-g++}" "${flags[@]}" test_ai_session_lifetime.cpp -o "$build/tests"
"$build/tests"
if [[ "${SANITIZE:-1}" == 1 ]]; then
  "${CXX:-g++}" "${flags[@]}" -O1 -fno-omit-frame-pointer -fsanitize=address,undefined test_ai_session_lifetime.cpp -o "$build/sanitized"
  # This managed executor runs under ptrace; LSan cannot run here. ASan/UBSan
  # still execute; override ASAN_OPTIONS outside this script on an LSan-capable host.
  ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0}" "$build/sanitized"
fi
