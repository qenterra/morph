#!/usr/bin/env python3
"""Verify the shipped Mac installer after extraction, without opening Installer."""
import hashlib, os, plistlib, subprocess, sys, tempfile
from pathlib import Path
from xml.etree import ElementTree as ET
def check(ok, text):
    if not ok: raise ValueError(text)
def digests(directory):
    result={}
    for path in directory.rglob('*'):
        check(not path.is_symlink(),'Unexpected symlink')
        if path.is_file(): result[path.relative_to(directory)] = hashlib.sha256(path.read_bytes()).digest()
    return result
pkg,vst,au,src=map(Path,sys.argv[1:])
with tempfile.TemporaryDirectory() as work:
    root=Path(work)/'product'
    subprocess.run(['/usr/sbin/pkgutil','--expand-full',str(pkg),str(root)],check=True)
    dist=ET.parse(root/'Distribution').getroot()
    check(dist.find('options').get('hostArchitectures')=='arm64' and dist.find('options').get('customize')=='always','Invalid architecture or missing choice')
    check(dist.find('volume-check/allowed-os-versions/os-version').get('min')=='12.0','Unexpected minimum version')
    choices={x.get('id'):x for x in dist.findall('choice')}
    check(set(choices)=={'vst3','au'} and choices['vst3'].get('start_selected')=='true' and choices['au'].get('start_selected')=='false','Incorrect default selection')
    check(len(list(root.rglob('PackageInfo')))==2,'Expected two separate components')
    for key in ('welcome','conclusion'):
        file=root/'Resources'/dist.find(key).get('file')
        check(file.exists(),'Missing installer page')
    for kind,ref,folder in [('vst3',vst,'VST3'),('au',au,'Components')]:
        unit=root/f'morph-{kind}.pkg'; payload=unit/'Payload'; info=ET.parse(unit/'PackageInfo').getroot()
        check(info.get('identifier')=='com.qenterra.morph.'+kind and info.get('version')=='1.0.0' and info.get('install-location')=='/','Unexpected identifier/version/destination')
        check(info.find('scripts') is None and not (unit/'Scripts').exists(),'No installer scripts permitted')
        base=Path('Library/Audio/Plug-Ins')/folder/ref.name
        docs=Path('Library/Documentation/QenTerra/Morph')/('AU' if kind=='au' else '')
        expected={base/k:v for k,v in digests(ref).items()}
        expected.update({docs/'docs/licenses'/k:v for k,v in digests(src/'docs/licenses').items()})
        for f in ('LICENSE','THIRD_PARTY_NOTICES.md'): expected[docs/f]=hashlib.sha256((src/f).read_bytes()).digest()
        check(digests(payload)==expected, f'{kind} payload mismatch or extraneous files')
        check(info.find('relocate/bundle') is None and info.find('upgrade-bundle/bundle') is not None,'Nonlocal relocation or no full replace')
        check(info.find('strict-identifier/bundle') is not None and info.find('update-bundle/bundle') is None,'Invalid bundle matching')
        bundle=payload/base
        check(os.access(bundle/'Contents/MacOS/Morph',os.X_OK),'Not executable')
        subprocess.run(['/usr/bin/codesign','--verify','--strict',str(bundle)],check=True)
        check(subprocess.check_output(['lipo','-archs',str(bundle/'Contents/MacOS/Morph')],text=True).strip()=='arm64','Wrong architecture')
        if kind=='au':
            d=plistlib.loads((bundle/'Contents/Info.plist').read_bytes())['AudioComponents'][0]
            check([d[k] for k in ('type','subtype','manufacturer','version')]==['augn','Qm01','Qent',65536],'Wrong AU registration')
        print(f'{kind}: verified {len(expected)} exact payload files')
print('Both independent receipts verified; defaults: VST3 on, AU off.')
