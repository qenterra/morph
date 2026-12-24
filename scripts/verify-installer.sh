#!/bin/bash
# Non-installing receipt, architecture, destination and payload verification.
set -euo pipefail
export LC_ALL=C COPYFILE_DISABLE=1
if [ "$#" -ne 3 ]; then
  printf 'Usage: %s <installer.pkg> <reference/Morph.vst3> <source-root>\n' "$0" >&2
  exit 2
fi
work=$(mktemp -d "${TMPDIR:-/tmp}/morph-pkg-check.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
/usr/sbin/pkgutil --expand-full "$1" "$work/product"
python3 - "$work/product" "$2" "$3" <<'PY'
import hashlib, os, plistlib, subprocess, sys
from pathlib import Path
from xml.etree import ElementTree as ET
root, reference, source = map(Path, sys.argv[1:])
def check(flag, why):
    if not flag: raise SystemExit(why)
info_files = list(root.rglob('PackageInfo')); check(len(info_files) == 1, 'Expected exactly one component')
info = ET.parse(info_files[0]).getroot()
check(info.get('identifier')=='com.qenterra.morph.vst3' and info.get('version')=='1.0.0' and info.get('install-location')=='/', 'Unexpected package identity or destination')
check(info.find('scripts') is None and not list(root.rglob('Scripts')), 'Installer scripts not allowed')
dist = ET.parse(root/'Distribution').getroot()
check(dist.find('options').get('hostArchitectures') == 'arm64', 'Unexpected hardware requirements')
check(dist.find('volume-check/allowed-os-versions/os-version').get('min') == '12.0', 'Unexpected OS requirements')
base = Path('Library/Audio/Plug-Ins/VST3/Morph.vst3')
docs = Path('Library/Documentation/QenTerra/Morph')
p = info_files[0].parent/'Payload'
def hashes(path):
    result = {}
    for f in path.rglob('*'):
        check(not f.is_symlink(), 'Unexpected symlink in payload')
        if f.is_file(): result[f.relative_to(path)] = hashlib.sha256(f.read_bytes()).digest()
    return result
expected = {base/k:v for k,v in hashes(reference).items()}
for name in ['LICENSE','THIRD_PARTY_NOTICES.md']:
    expected[docs/name] = hashlib.sha256((source/name).read_bytes()).digest()
expected.update({docs/'docs'/'licenses'/k:v for k,v in hashes(source/'docs'/'licenses').items()})
actual = hashes(p)
check(expected == actual, 'Payload does not match the reference bundle and the declared license files')
for f in (p/docs).rglob('*'):
    if f.is_file(): check((f.stat().st_mode & 0o444) == 0o444, 'Unreadable license file: '+str(f))
bundles = info.findall('bundle')
check(len(bundles) == 1 and bundles[0].get('id') == 'com.qenterra.morph' and Path(bundles[0].get('path','')) == base, 'Unexpected bundle metadata: '+str([x.attrib for x in bundles]))
check(info.find('upgrade-bundle/bundle') is not None, 'Existing bundle must be replaced as a unit')
check(info.find('relocate/bundle') is None, 'Installer must not relocate existing copies')
check(info.find('strict-identifier/bundle') is not None, 'Bundle ID mismatch must not be ignored')
check(info.find('update-bundle/bundle') is None, 'Fresh installation must be supported')
check(bundles[0].get('CFBundleVersion') == '1.0.0', 'Missing bundle receipt version')
for key in ('welcome','readme','conclusion'):
    ref=dist.find(key)
    check(ref is not None and (root/'Resources'/ref.get('file')).is_file(), 'Missing product resource '+key)
binary = p/base/'Contents'/'MacOS'/'Morph'
check(os.access(binary, os.X_OK), 'Plug-in executable bit missing')
subprocess.run(['/usr/bin/codesign','--verify','--strict',str(p/base)],check=True)
check(subprocess.check_output(['/usr/bin/lipo','-archs',str(binary)],text=True).strip()=='arm64','Wrong architecture')
print(f'Verified {len(actual)} files: exact plug-in + license payload; no install scripts, relocation, AU or other files.')
PY
