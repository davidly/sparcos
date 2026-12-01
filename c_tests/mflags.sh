#!/bin/bash
set -e
source "$(dirname -- "$0")/../tools/test-toolchain.sh"
echo | "$gcc" -dM -E -
