#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
git ls-files '*.hpp' '*.cpp' | xargs clang-format -i
echo "Formatting complete!"