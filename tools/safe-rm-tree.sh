#!/bin/sh
set -eu

if [ "$#" -eq 0 ]; then
    echo "refusing recursive removal without an explicit target" >&2
    exit 2
fi

worktree=$(realpath -m -s -- .)
for requested do
    case $requested in
        ''|/|//|.|..)
            echo "refusing unsafe recursive removal target: $requested" >&2
            exit 2
            ;;
    esac
    target=$(realpath -m -s -- "$requested")
    case $target in
        /|"$worktree")
            echo "refusing broad recursive removal target: $target" >&2
            exit 2
            ;;
    esac
    rm -rf -- "$target"
done
