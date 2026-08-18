#!/bin/sh
set -eu

if [ "$#" -eq 0 ]; then
    echo "refusing recursive removal without an explicit target" >&2
    exit 2
fi

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
worktree=$(realpath -m -- "$script_dir/..")
temp_root=$(realpath -m -- "${TMPDIR:-/tmp}")
for requested do
    case $requested in
        ''|/|//|.|..)
            echo "refusing unsafe recursive removal target: $requested" >&2
            exit 2
            ;;
    esac
    target=$(realpath -m -- "$requested")
    case $target in
        /|"$worktree"|"$temp_root")
            echo "refusing broad recursive removal target: $target" >&2
            exit 2
            ;;
    esac
    case $target in
        "$worktree"/*|"$temp_root"/*) ;;
        *)
            echo "refusing recursive removal outside worktree or temporary root: $target" >&2
            exit 2
            ;;
    esac
    rm -rf -- "$target"
done
