#!/bin/bash
# Run both suites from their own directories; forward emulator selections.
script_dir="$(cd -- "$(dirname -- "$0")" && pwd)" || exit 1
status=0
for suite in c_tests f_tests; do
    echo "Running $suite"
    (cd "$script_dir/$suite" && bash ./runall.sh "$@") || status=1
done
exit "$status"
