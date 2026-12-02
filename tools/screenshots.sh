#!/bin/sh
# Regenerate the README screenshots from the real game screens.
#   tools/screenshots.sh [renderer]    renderer: scalar (default) or gl
# Needs a built bin/kilix-billiards; ImageMagick (convert) turns the PNGs
# into compact JPEGs when it is installed.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
renderer=${1:-scalar}
out="$here/docs/screenshots"
work=$(mktemp -d)
trap 'rm -f "$work"/*.png; rmdir "$work"' EXIT
mkdir -p "$out"
for scene in title setup aim spin overhead cpu nine challenge help; do
    KILIX_BILLIARDS_DATA_DIR="$here" "$here/bin/kilix-billiards" \
        --screenshot "$work/$scene.png" "$scene" 1280 800 --renderer="$renderer"
    if command -v convert >/dev/null 2>&1; then
        convert "$work/$scene.png" -strip -quality 86 "$out/$scene.jpg"
    else
        cp "$work/$scene.png" "$out/$scene.png"
    fi
done
