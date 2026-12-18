#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
exe=$(mktemp)
trap 'rm -f "$exe"' EXIT
g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie -Itests/stubs -Isrc tests/check.cpp -o "$exe"
"$exe"
