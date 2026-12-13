#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d /tmp/hud-batch-tests.XXXXXX)
trap 'rm -rf "$out"' EXIT
for source in tests/*_test.cpp; do
 if [[ "$source" == tests/corrective_apply_test.cpp || "$source" == tests/protection_receipt_test.cpp ]]; then continue; fi
 name=$(basename "$source" .cpp)
 g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation "$source" -o "$out/$name"
 "$out/$name"
done
./run_apply_tests.sh
g++ -std=c++17 -Wall -Wextra -Werror -pedantic -Itests/protection_d3d9 tests/protection_receipt_test.cpp -o "$out/protection_receipt_test"
"$out/protection_receipt_test"
python tests/test_corrective_loader.py
python tests/test_corrective_abi.py
python tests/test_manifest.py
python tests/test_loader_contract.py
python tests/transaction_source_test.py
python tests/test_batch_integration.py
python abi/test_contract.py
python abi/test_batch_emulator.py
printf '%s\n' 'Portable/emulated checks passed. NOT Windows/native/game/GPU validation.'
