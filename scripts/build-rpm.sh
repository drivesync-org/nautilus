#!/usr/bin/env bash
set -euo pipefail
source_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
output="$(realpath -m "${1:-$source_dir/dist}")"
spec="$source_dir/packaging/rpm/drivesync-nautilus.spec"
name="$(rpmspec -q --srpm --qf '%{name}' "$spec")"
version="$(rpmspec -q --srpm --qf '%{version}' "$spec")"
topdir="$(mktemp -d)"
trap 'rm -rf "$topdir"' EXIT
mkdir -p "$topdir/SOURCES" "$output"
# Include local edits to tracked files, but never host build outputs.
git -C "$source_dir" -c safe.directory="$source_dir" ls-files -z --cached |
    tar -C "$source_dir" --null --no-recursion -T - --transform="s|^|$name-$version/|" -czf "$topdir/SOURCES/$name-$version.tar.gz"
tar -tzf "$topdir/SOURCES/$name-$version.tar.gz" >/dev/null
rpmbuild --define "_topdir $topdir" -ba "$spec"
mapfile -d '' packages < <(find "$topdir/RPMS" -type f -name '*.rpm' -print0)
(( ${#packages[@]} > 0 ))
cp -- "${packages[@]}" "$output/"
