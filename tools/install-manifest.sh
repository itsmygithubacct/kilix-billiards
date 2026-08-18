#!/bin/sh
set -eu

root=${1-}
manifest=${2-}
shift 2

if [ -z "$root" ]; then root=/; fi
case $manifest in
    ''|/*|..|../*|*/../*)
        echo "unsafe install manifest path: $manifest" >&2
        exit 2
        ;;
esac

manifest_path=$root/$manifest
manifest_tmp=$manifest_path.tmp
: > "$manifest_tmp"
for relative do
    case $relative in
        ''|/*|..|../*|*/../*)
            echo "unsafe installed path: $relative" >&2
            rm -f -- "$manifest_tmp"
            exit 2
            ;;
    esac
    if [ ! -f "$root/$relative" ] || [ -L "$root/$relative" ]; then
        echo "installed regular file is missing: $relative" >&2
        rm -f -- "$manifest_tmp"
        exit 1
    fi
    digest=$(sha256sum "$root/$relative" | awk '{print $1}')
    printf '%s  %s\n' "$digest" "$relative" >> "$manifest_tmp"
done
chmod 0644 "$manifest_tmp"
mv -f -- "$manifest_tmp" "$manifest_path"
