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

cmake -S "$root" -B "$build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$build_dir" --parallel "$jobs"

ctest --test-dir "$build_dir" --output-on-failure
if ! smoke="$(QT_QPA_PLATFORM=offscreen "$build_dir/DNote" --smoke-test 2>/dev/null)"; then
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

if ! package_smoke="$(QT_QPA_PLATFORM=offscreen "$check_dir/usr/bin/DNote" --smoke-test 2>/dev/null)"; then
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
sha="$(sha256sum "$package" | awk '{print $1}')"
echo "$sha  $package"

dist_dir="$root/dist"
mkdir -p "$dist_dir"
manifest="$dist_dir/dnote_${version}_${arch}-update.json"
release_notes_file="${DNOTE_RELEASE_NOTES_FILE:-}"
notes_json='""'
if [[ -n "$release_notes_file" && -f "$release_notes_file" ]]; then
    if command -v python3 >/dev/null 2>&1; then
        notes_json="$(python3 -c 'import json,sys; print(json.dumps(open(sys.argv[1], encoding="utf-8").read().strip()))' "$release_notes_file")"
    fi
fi
package_size="$(stat -c %s "$package")"
published_at="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
cat > "$manifest" <<EOF
{
  "version": "$version",
  "channel": "${DNOTE_UPDATE_CHANNEL:-stable}",
  "platform": "linux",
  "arch": "$arch",
  "publishedAt": "$published_at",
  "mandatory": false,
  "package": {
    "url": "https://8.141.113.19/downloads/$(basename "$package")",
    "size": $package_size,
    "sha256": "$sha"
  },
  "releaseNotes": $notes_json
}
EOF
echo "update manifest: $manifest"
