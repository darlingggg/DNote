#!/usr/bin/env bash
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="$root/build-deb"
jobs="${DNOTE_JOBS:-6}"

version="$(sed -n 's/^[[:space:]]*project(DNote[[:space:]]\+VERSION[[:space:]]\+\([^ )]\+\).*/\1/p' "$root/CMakeLists.txt" | head -n 1)"
if [[ -z "$version" ]]; then
    echo "failed to parse DNote version from CMakeLists.txt" >&2
    exit 1
fi
arch="$(dpkg --print-architecture)"

cmake -S "$root" -B "$build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DDNOTE_WEB_UI=ON
cmake --build "$build_dir" --parallel "$jobs"

ctest --test-dir "$build_dir" --output-on-failure
# Native GTK children need an X display. Use a private display when available.
runner=()
if command -v xvfb-run >/dev/null; then
    runner=(xvfb-run -a)
fi
if ! smoke="$(QT_QPA_PLATFORM=xcb "${runner[@]}" "$build_dir/DNote" --smoke-test)"; then
    echo "build smoke test failed: $smoke" >&2
    exit 1
fi
if [[ "$smoke" != *"SMOKE OK"* ]]; then
    echo "unexpected build smoke output: $smoke" >&2
    exit 1
fi
echo "$smoke"
desktop-file-validate "$root/data/dnote.desktop"

cmake --build "$build_dir" --target package

package="$build_dir/dnote_${version}_${arch}.deb"
if [[ ! -f "$package" ]]; then
    echo "package not found: $package" >&2
    exit 1
fi

check_dir="$(mktemp -d "${TMPDIR:-/tmp}/dnote-package-check.XXXXXX")"
trap 'rm -rf "$check_dir"' EXIT
dpkg-deb -x "$package" "$check_dir"

actual_version="$(QT_QPA_PLATFORM=offscreen "$check_dir/usr/bin/DNote" --version 2>/dev/null | tail -n 1)"
expected_version="DNote $version"
if [[ "$actual_version" != "$expected_version" ]]; then
    echo "version mismatch: expected '$expected_version', got '$actual_version'" >&2
    exit 1
fi
echo "$actual_version"

if ! package_smoke="$(PATH=/usr/bin:/bin QT_QPA_PLATFORM=xcb "${runner[@]}" "$check_dir/usr/bin/DNote" --smoke-test)"; then
    echo "package smoke test failed: $package_smoke" >&2
    exit 1
fi
if [[ "$package_smoke" != *"SMOKE OK"* ]]; then
    echo "unexpected package smoke output: $package_smoke" >&2
    exit 1
fi
echo "$package_smoke"
desktop-file-validate "$check_dir/usr/share/applications/dnote.desktop"

echo "package: $package"
ls -l "$package"
sha256sum "$package"
