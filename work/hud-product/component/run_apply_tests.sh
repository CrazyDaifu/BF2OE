#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -pedantic -pthread -Itests/fake_d3d9 tests/corrective_apply_test.cpp -o "$build/corrective_apply_test"
"$build/corrective_apply_test" tests/fixtures
