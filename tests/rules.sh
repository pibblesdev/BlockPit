#!/bin/bash
# Tests the game rules on the PC, with memory and overflow checks. No PS5, no Unreal.
set -e; t=$(mktemp -d); trap 'rm -rf $t' EXIT
g++ -std=c++20 -O2 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -I"$(dirname "$0")/../Source/BlockPit" "$(dirname "$0")/rules.cpp" -o $t/rules && $t/rules
