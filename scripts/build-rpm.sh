#!/usr/bin/env bash
set -euo pipefail
source_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
output="$(realpath -m "${1:-$source_dir/dist}")"
version="$(cat "$source_dir/VERSION")"
python3 "$source_dir/scripts/release-metadata.py" "v$version"
rpm_version="$(python3 "$source_dir/scripts/release-metadata.py" "v$version" | sed -n 's/^rpm_version=//p')"
name=drivesync-nautilus
topdir="$(mktemp -d)"
trap 'rm -rf "$topdir"' EXIT
mkdir -p "$topdir/SOURCES" "$topdir/SPECS" "$output"
# Archive tracked working-tree files; stage newly added files before local builds.
git -C "$source_dir" -c safe.directory="$source_dir" ls-files -z --cached |
    tar -C "$source_dir" --null --no-recursion -T - --transform="s|^|$name-$rpm_version/|" -czf "$topdir/SOURCES/$name-$rpm_version.tar.gz"
sed "s/^Version:.*/Version: $rpm_version/" "$source_dir/packaging/rpm/$name.spec" > "$topdir/SPECS/$name.spec"
mode=-ba
if [[ "${SRPM_ONLY:-0}" == 1 ]]; then mode=-bs; fi
rpmbuild --define "_topdir $topdir" "$mode" "$topdir/SPECS/$name.spec"
find "$topdir" -type f -name '*.rpm' -exec cp -- '{}' "$output/" \;
