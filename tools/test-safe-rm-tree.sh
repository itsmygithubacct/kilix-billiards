#!/bin/sh
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
worktree=$(CDPATH= cd -- "$script_dir/.." && pwd)
helper=$script_dir/safe-rm-tree.sh
fixture=$worktree/build/safe-rm-tree-test

mkdir -p "$fixture/child"
touch "$fixture/child/marker"
(
    cd "$worktree"
    "$helper" "$fixture/child"
)
test ! -e "$fixture/child"

for forbidden in / "${TMPDIR:-/tmp}" "$worktree" "$(dirname -- "$worktree")"; do
    if (cd "$worktree" && "$helper" "$forbidden") >/dev/null 2>&1; then
        echo "unsafe cleanup target unexpectedly accepted: $forbidden" >&2
        exit 1
    fi
done

rmdir "$fixture"
echo "recursive cleanup boundary tests passed"
