#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Compile only the engine and smoke test. No submodules or generated project.
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
pids=()
objects=()
for source in engine/*.cpp tests/engine/QuickSmoke.cpp; do
    object="$work/${source##*/}.o"
    objects+=("$object")
    "${CXX:-c++}" -std=c++20 -O1 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror \
        -Iengine -c "$source" -o "$object" &
    pids+=("$!")
done
node --test tools/listening-page.test.mjs &
pids+=("$!")
cmake -DROOT="$PWD" -P tests/check_spdx.cmake &
pids+=("$!")
status=0
for pid in "${pids[@]}"; do
    wait "$pid" || status=1
done
if ((status)); then exit 1; fi
"${CXX:-c++}" "${objects[@]}" -o "$work/smoke"
"$work/smoke"
