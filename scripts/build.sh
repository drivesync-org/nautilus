#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
target="${1:-fedora}"
version="${2:-45}"
case "$target:$version" in
    fedora:43|fedora:44|fedora:45|fedora:rawhide) ;;
    *) echo "Unsupported build target: $target:$version" >&2; exit 2 ;;
esac
image="localhost/drivesync-nautilus-build:$target-$version"
output="$root/dist/$target-$version"
mkdir -p "$output"
podman build --build-arg "FEDORA=$version" -t "$image" -f "$root/containers/fedora.Containerfile" "$root/containers"
podman run --rm --userns=keep-id --user "$(id -u):$(id -g)" \
    -v "$root:/src:ro,z" -v "$output:/out:rw,z" \
    "$image" bash /src/scripts/build-rpm.sh /out
