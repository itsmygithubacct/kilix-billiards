#!/bin/sh
set -eu

archive=${1-}
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
case $archive in
    /*) ;;
    *) archive=$PWD/$archive ;;
esac
if [ ! -f "$archive" ]; then
    echo "qualification package is missing: $archive" >&2
    exit 2
fi

work=$(mktemp -d "${TMPDIR:-/tmp}/kilix-billiards-update.XXXXXX")
cleanup() { "$script_dir/safe-rm-tree.sh" "$work"; }
trap cleanup EXIT HUP INT TERM
store=$work/store
releases=$store/releases
mkdir -p "$releases" "$work/home/.config/kilix-billiards" "$work/home/.local/state/kilix-billiards"
printf '%s\n' 'camera=reviewed' > "$work/home/.config/kilix-billiards/settings.conf"
printf '%s\n' 'save-state-v1' > "$work/home/.local/state/kilix-billiards/match.save"
state_before=$(sha256sum "$work/home/.config/kilix-billiards/settings.conf" \
    "$work/home/.local/state/kilix-billiards/match.save")

tree_hash() {
    (cd "$1" && find . -type f -print0 | LC_ALL=C sort -z | xargs -0 sha256sum | sha256sum | awk '{print $1}')
}

verify_stage() {
    stage=$1
    manifest=$stage/usr/local/share/doc/kilix-billiards/.install-manifest.sha256
    test -f "$manifest" && test ! -L "$manifest"
    if find "$stage" -type l -print -quit | grep -q .; then
        echo "candidate contains a symbolic link" >&2
        return 1
    fi
    awk '{p=$2; if (p=="" || p ~ /^\// || p ~ /(^|\/)\.\.($|\/)/) exit 1}' "$manifest"
    (cd "$stage" && sha256sum -c "${manifest#"$stage"/}" >/dev/null)
}

publish() {
    candidate=$1
    digest=$(sha256sum "$candidate" | awk '{print $1}')
    release=$releases/$digest
    if [ ! -d "$release" ]; then
        stage=$(mktemp -d "$releases/.candidate.XXXXXX")
        if ! tar -tzf "$candidate" | awk \
            '$0 ~ /^\// || $0 ~ /(^|\/)\.\.($|\/)/ {exit 1}'; then
            "$script_dir/safe-rm-tree.sh" "$stage"
            return 1
        fi
        if ! tar -tvzf "$candidate" | awk \
            '{kind=substr($1,1,1); if (kind != "-" && kind != "d") exit 1}'; then
            "$script_dir/safe-rm-tree.sh" "$stage"
            return 1
        fi
        if ! tar -xzf "$candidate" -C "$stage" || ! verify_stage "$stage"; then
            "$script_dir/safe-rm-tree.sh" "$stage"
            return 1
        fi
        mv "$stage" "$release"
    fi
    if [ "${KILIX_QUALIFY_FAIL_BEFORE_PUBLISH:-0}" = 1 ]; then
        echo "injected interruption before atomic publication" >&2
        return 75
    fi
    next=$store/.current.$$
    ln -s "releases/$digest" "$next"
    mv -Tf "$next" "$store/current"
}

# Produce a deterministic, valid prior candidate from the generated package.
# Only its installed documentation marker differs; all executable/content paths
# remain the real package output and its manifest is regenerated accordingly.
prior_root=$work/prior-root
mkdir -p "$prior_root"
tar -xzf "$archive" -C "$prior_root"
printf '%s\n' 'qualification-prior-candidate' >> \
    "$prior_root/usr/local/share/doc/kilix-billiards/README.md"
manifest=$prior_root/usr/local/share/doc/kilix-billiards/.install-manifest.sha256
readme_rel=usr/local/share/doc/kilix-billiards/README.md
readme_hash=$(sha256sum "$prior_root/$readme_rel" | awk '{print $1}')
awk -v hash="$readme_hash" -v path="$readme_rel" \
    '$2 == path {$1=hash} {print $1 "  " $2}' "$manifest" > "$manifest.new"
mv "$manifest.new" "$manifest"
prior=$work/prior.tar.gz
tar --sort=name --mtime='UTC 2026-01-01' --owner=0 --group=0 --numeric-owner \
    --format=gnu -C "$prior_root" -cf - . | gzip -n > "$prior"

publish "$prior"
prior_hash=$(tree_hash "$store/current")
prior_target=$(readlink "$store/current")
publish "$archive"
current_target=$(readlink "$store/current")
test "$current_target" != "$prior_target"
KILIX_BILLIARDS_DATA_DIR="$store/current/usr/local/share/kilix-billiards" \
    "$store/current/usr/local/bin/kilix-billiards" --selftest 1337 10 >/dev/null
(cd / && KILIX_BILLIARDS_DATA_DIR="$store/current/usr/local/share/kilix-billiards" \
    "$store/current/usr/local/bin/kilix-billiards" --asset-check >/dev/null)

# A corrupt candidate must fail validation without changing the live pointer.
tampered_root=$work/tampered-root
mkdir -p "$tampered_root"
tar -xzf "$archive" -C "$tampered_root"
printf '%s\n' tampered >> "$tampered_root/usr/local/bin/kilix-billiards"
tampered=$work/tampered.tar.gz
tar -C "$tampered_root" -czf "$tampered" .
before_failure=$(readlink "$store/current")
if publish "$tampered" 2>/dev/null; then
    echo "tampered update unexpectedly succeeded" >&2
    exit 1
fi
test "$(readlink "$store/current")" = "$before_failure"

# An interruption after validation but before the rename also preserves live.
if KILIX_QUALIFY_FAIL_BEFORE_PUBLISH=1 publish "$prior" 2>/dev/null; then
    echo "interrupted update unexpectedly succeeded" >&2
    exit 1
fi
test "$(readlink "$store/current")" = "$before_failure"

# Rollback republishes the exact immutable prior tree.
publish "$prior"
test "$(tree_hash "$store/current")" = "$prior_hash"
test "$state_before" = "$(sha256sum "$work/home/.config/kilix-billiards/settings.conf" \
    "$work/home/.local/state/kilix-billiards/match.save")"
echo "package lifecycle qualification passed: update rollback tamper interruption state assets"
