#!/bin/bash
# Assemble verified AU + VST3 bundles without installing either format.
# Usage: build-macos-formats-installer.sh path/to/Morph.vst3 path/to/Morph.component output-directory
set -euo pipefail
export LC_ALL=C COPYFILE_DISABLE=1
test "$#" -eq 3 || { echo "Expected VST3 bundle, AU bundle and output directory" >&2; exit 2; }
src=$(cd "$(dirname "$0")/.." && pwd -P)
vst=$(cd "$1" && pwd -P); au=$(cd "$2" && pwd -P)
out=$3; mkdir -p "$out"; out=$(cd "$out" && pwd -P)
work=$(mktemp -d "${TMPDIR:-/tmp}/morph-formats.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
pkg="$out/morph-1.0.0-plugins-macos-arm64.pkg"; test ! -e "$pkg"
mkdir -p "$work/components" "$work/resources"
for format in vst3 au; do
  if [[ "$format" == vst3 ]]; then bundle="$vst"; name=Morph.vst3; root=VST3; docs=Library/Documentation/QenTerra/Morph; else bundle="$au"; name=Morph.component; root=Components; docs=Library/Documentation/QenTerra/Morph/AU; fi
  test "$(basename "$bundle")" = "$name"; test -z "$(find "$bundle" -type l -print -quit)"
  /usr/bin/codesign --verify --strict "$bundle"
  test "$(/usr/bin/lipo -archs "$bundle/Contents/MacOS/Morph")" = arm64
  plist="$bundle/Contents/Info.plist"
  for field in CFBundleVersion CFBundleShortVersionString; do test "$(/usr/libexec/PlistBuddy -c "Print $field" "$plist")" = 1.0.0; done
  test "$(/usr/libexec/PlistBuddy -c 'Print CFBundleIdentifier' "$plist")" = com.qenterra.morph
  dest=Library/Audio/Plug-Ins/$root/$name; payload="$work/$format"
  mkdir -p "$payload/$(dirname "$dest")" "$payload/$docs/docs"
  ditto --norsrc --noextattr "$bundle" "$payload/$dest"
  cp "$src/LICENSE" "$src/THIRD_PARTY_NOTICES.md" "$payload/$docs/"
  ditto --norsrc --noextattr "$src/docs/licenses" "$payload/$docs/docs/licenses"
  find "$payload/$docs" -type d -exec chmod 0755 {} +
  find "$payload/$docs" -type f -exec chmod 0644 {} +
  /usr/bin/pkgbuild --analyze --root "$payload" "$work/$format.plist"
  python3 - "$work/$format.plist" "$dest" <<'PY'
import plistlib,sys
from pathlib import Path
p=Path(sys.argv[1]); rows=plistlib.loads(p.read_bytes())
if len(rows)!=1 or rows[0].get('RootRelativeBundlePath')!=sys.argv[2]: raise SystemExit('Unexpected bundle layout')
rows[0].update(BundleIsRelocatable=False,BundleIsVersionChecked=False,BundleHasStrictIdentifier=True,BundleOverwriteAction='upgrade')
p.write_bytes(plistlib.dumps(rows))
PY
  /usr/bin/pkgbuild --root "$payload" --identifier "com.qenterra.morph.$format" --version 1.0.0 --install-location / --ownership recommended --component-plist "$work/$format.plist" "$work/components/morph-$format.pkg"
done
r="$src/packaging/macos/formats"
xcrun swift "$r/installer-pages.swift" "$r/qenterra-wordmark.svg" "$work/resources"
if [ -n "${MORPH_INSTALLER_IDENTITY:-}" ]; then
  productbuild --sign "$MORPH_INSTALLER_IDENTITY" --distribution "$r/distribution.xml" --resources "$work/resources" --package-path "$work/components" "$work/product.pkg"
else
  productbuild --distribution "$r/distribution.xml" --resources "$work/resources" --package-path "$work/components" "$work/product.pkg"
fi
"$src/scripts/verify-macos-formats-installer.py" "$work/product.pkg" "$vst" "$au" "$src"
cp "$work/product.pkg" "$pkg"
shasum -a 256 "$pkg"
