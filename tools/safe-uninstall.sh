#!/bin/sh
set -eu

root=${1-}
manifest=${2-}
if [ -z "$root" ]; then root=/; fi
case $manifest in
    ''|/*|..|../*|*/../*)
        echo "unsafe install manifest path: $manifest" >&2
        exit 2
        ;;
esac

manifest_path=$root/$manifest
if [ ! -f "$manifest_path" ] || [ -L "$manifest_path" ]; then
    echo "refusing uninstall: trusted install manifest is missing" >&2
    exit 1
fi

modified=0
while IFS= read -r record; do
    digest=${record%%  *}
    relative=${record#*  }
    case $digest:$relative in
        *[!0-9a-f]*:*|*:|*:/*|*:..|*:../*|*:*/../*)
            echo "refusing uninstall: invalid manifest record" >&2
            exit 2
            ;;
    esac
    target=$root/$relative
    if [ ! -e "$target" ] && [ ! -L "$target" ]; then continue; fi
    if [ -L "$target" ] || [ ! -f "$target" ]; then
        echo "preserving changed installed path: $target" >&2
        modified=1
        continue
    fi
    actual=$(sha256sum "$target" | awk '{print $1}')
    if [ "$actual" != "$digest" ]; then
        echo "preserving modified installed file: $target" >&2
        modified=1
        continue
    fi
    rm -f -- "$target"
done < "$manifest_path"

if [ "$modified" -ne 0 ]; then
    echo "uninstall incomplete: modified files were preserved" >&2
    exit 1
fi
rm -f -- "$manifest_path"
