#!/bin/bash
# Build the native product archive without writing to the local plug-in directories.
set -euo pipefail
export LC_ALL=C COPYFILE_DISABLE=1
if [ "$#" -ne 3 ]; then
  printf 'Usage: %s <Morph.vst3> <source-root> <output-directory>\n' "$0" >&2
  exit 2
fi
plugin=$(cd -- "$1" && pwd -P)
source_root=$(cd -- "$2" && pwd -P)
mkdir -p "$3"; out=$(cd -- "$3" && pwd -P)
resources=$(cd -- "$(dirname -- "$0")/../packaging/macos" && pwd -P)
version=1.0.0
product="morph-${version}-macos-arm64.pkg"
[ ! -e "$out/$product" ] || { echo "Refusing to overwrite $out/$product" >&2; exit 1; }
[ "$(basename -- "$plugin")" = Morph.vst3 ]
[ -z "$(find "$plugin" -type l -print -quit)" ] || { echo "Unexpected symlink in plug-in" >&2; exit 1; }
plist="$plugin/Contents/Info.plist"
[ "$(/usr/libexec/PlistBuddy -c 'Print CFBundleIdentifier' "$plist")" = com.qenterra.morph ]
[ "$(/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' "$plist")" = "$version" ]
[ "$(/usr/libexec/PlistBuddy -c 'Print CFBundleVersion' "$plist")" = "$version" ]
exe=$(/usr/libexec/PlistBuddy -c 'Print CFBundleExecutable' "$plist")
[ "$exe" = Morph ]
[ "$(/usr/bin/lipo -archs "$plugin/Contents/MacOS/$exe")" = arm64 ]
/usr/bin/codesign --verify --strict --verbose=1 "$plugin"
work=$(mktemp -d "${TMPDIR:-/tmp}/morph-pkg.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
base='Library/Audio/Plug-Ins/VST3'
docs='Library/Documentation/QenTerra/Morph'
payload="$work/payload"; res="$work/resources"
mkdir -p "$payload/$base" "$payload/$docs/docs/licenses" "$res" "$work/components"
/usr/bin/ditto --noextattr --norsrc "$plugin" "$payload/$base/Morph.vst3"
cp "$source_root/LICENSE" "$payload/$docs/LICENSE"
cp "$source_root/THIRD_PARTY_NOTICES.md" "$payload/$docs/THIRD_PARTY_NOTICES.md"
[ -d "$source_root/docs/licenses" ] && [ -n "$(find "$source_root/docs/licenses" -type f -print -quit)" ]
[ -z "$(find "$source_root/docs/licenses" -type l -print -quit)" ]
/usr/bin/ditto --noextattr --norsrc "$source_root/docs/licenses" "$payload/$docs/docs/licenses"
# Public notices must remain readable after ownership becomes root:wheel even
# when the source checkout was created using a private umask.
find "$payload/$docs" -type d -exec chmod 0755 {} +
find "$payload/$docs" -type f -exec chmod 0644 {} +
cp "$resources/welcome.txt" "$resources/conclusion.txt" "$res/"
{
  printf 'Morph 1.0.0: licenses and source availability\n\n'
  printf 'The original Morph code and the combined plug-in have different license terms. The full corresponding source archive is morph-1.0.0-source.tar.gz in the same release as this installer.\n\n'
  cat "$source_root/LICENSE"
  printf '\n\n'
  cat "$source_root/THIRD_PARTY_NOTICES.md"
} > "$res/notices.txt"
# Force a full replacement only at the destination, never relocate other copies.
/usr/bin/pkgbuild --analyze --root "$payload" "$work/bundles.plist"
python3 - "$work/bundles.plist" "$base/Morph.vst3" <<'PYPLIST'
import plistlib, sys
from pathlib import Path
p=Path(sys.argv[1]); rows=plistlib.loads(p.read_bytes())
if len(rows)!=1 or rows[0].get('RootRelativeBundlePath')!=sys.argv[2]:
    raise SystemExit('Unexpected bundle layout')
rows[0].update(BundleIsRelocatable=False, BundleIsVersionChecked=False,
               BundleHasStrictIdentifier=True, BundleOverwriteAction='upgrade')
p.write_bytes(plistlib.dumps(rows))
PYPLIST
/usr/bin/pkgbuild --root "$payload" --identifier com.qenterra.morph.vst3 --version "$version" \
  --install-location / --ownership recommended --component-plist "$work/bundles.plist" "$work/components/morph-vst3.pkg"
args=()
if [ -n "${MORPH_INSTALLER_IDENTITY:-}" ]; then args+=(--sign "$MORPH_INSTALLER_IDENTITY"); fi
/usr/bin/productbuild --distribution "$resources/distribution.xml" --resources "$res" \
  --package-path "$work/components" ${args[@]+"${args[@]}"} "$work/$product"
# Re-extract the full archive and validate the actual artifact, not just the input.
"$(dirname -- "$0")/verify-installer.sh" "$work/$product" "$plugin" "$source_root"
cp "$work/$product" "$out/$product"
/usr/bin/shasum -a 256 "$out/$product"
