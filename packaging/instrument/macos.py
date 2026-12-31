#!/usr/bin/env python3
"""Build a local AU/VST3 installer with non-mutating conflict checks, never install it."""
import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import plistlib
import re
import shutil
import subprocess as sp
import tempfile
from xml.etree import ElementTree as ET

NAME = "Morph"
BUNDLE_NAME = "Morph 1.1"
ID = "com.qenterra.morph.instrument"
VERSION = "1.1.0"
ROOT = Path(__file__).resolve().parents[2]
KINDS = {"vst3": ("VST3", ".vst3"), "au": ("Components", ".component")}


def check(condition, reason):
    if not condition:
        raise ValueError(reason)


def run(*args):
    return sp.check_output(list(map(str, args)), text=True)


def inventory(root):
    paths = sorted(root.rglob("*"))
    check(not any(p.is_symlink() for p in paths), "No symlinks are expected in payload")
    return {p.relative_to(root).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in paths if p.is_file()}


def validate(bundle, kind):
    check(not bundle.is_symlink() and bundle.is_dir() and bundle.name == BUNDLE_NAME + KINDS[kind][1],
          "Expected an instrument bundle, not the legacy effect: " + str(bundle))
    files = inventory(bundle)
    d = plistlib.loads((bundle/"Contents/Info.plist").read_bytes())
    for key, value in {"CFBundleIdentifier": ID, "CFBundleExecutable": BUNDLE_NAME,
                       "CFBundleName": NAME, "CFBundleDisplayName": NAME,
                       "CFBundleVersion": VERSION, "CFBundleShortVersionString": VERSION}.items():
        check(d.get(key) == value, f"Wrong {key}")
    check(d.get("CFBundleIconFile") == "morph.icns" and
          (bundle/"Contents/Resources/morph.icns").read_bytes() == (ROOT/"packaging/assets/morph.icns").read_bytes(),
          "Missing or different approved native icon")
    exe = bundle/"Contents/MacOS"/BUNDLE_NAME
    check(os.access(exe, os.X_OK), "Not executable")
    run("/usr/bin/codesign", "--verify", "--strict", bundle)
    check(run("/usr/bin/lipo","-archs",exe).strip()=="arm64", "Not arm64")
    deployment = re.search(r"^\s*minos\s+(\S+)", run("xcrun","vtool","-show-build",exe), re.M)
    check(deployment and tuple(map(int,deployment[1].split(".")[:2])) == (12,0),
          "Binary must be compiled for macOS 12.0, not merely labelled compatible")
    symbols={line.split()[-1] for line in run("/usr/bin/nm","-gU",exe).splitlines() if line.strip()}
    if kind == "au":
        entries=d.get("AudioComponents",[])
        check(len(entries)==1 and [entries[0].get(k) for k in ("type","subtype","manufacturer","factoryFunction","version")]
              == ["aumu","QmI1","Qent","Morph_InstrumentAUFactory",65792] and
              entries[0].get("name") == "QenTerra: Morph", "Wrong Audio Unit identity or display name")
        expected={"_Morph_InstrumentAUFactory","_JuceAUFactory"}
    else:
        raw=(bundle/"Contents/Resources/moduleinfo.json").read_text()
        meta=json.loads(re.sub(r",\s*(?=[}\]])", "", raw))
        classes=[c for c in meta["Classes"] if c.get("Category")=="Audio Module Class"]
        check(meta["Name"]==BUNDLE_NAME and meta["Version"]==VERSION and len(classes)==1 and
              all(c.get("Name")==NAME for c in meta["Classes"]) and
              {c.get("CID") for c in meta["Classes"]}=={
                  "ABCDEF019182FAEB51656E74516D4931",
                  "ABCDEF011234ABCD51656E74516D4931",
                  "ABCDEF01C0DEF00D51656E74516D4931"} and
              classes[0]["CID"]=="ABCDEF019182FAEB51656E74516D4931" and
              classes[0]["Sub Categories"]==["Instrument","Synth"], "Wrong VST3 class or categories")
        expected={"_GetPluginFactory","_bundleEntry","_bundleExit"}
    check(symbols==expected, f"{kind} leaked/missing entry points: {symbols ^ expected}")
    return files


def welcome_resources(root):
    root.mkdir()
    icon = root / "welcome-icon.png"
    run("/usr/bin/sips", "-z", "256", "256", ROOT / "docs/images/morph-icon.png", "--out", icon)
    image = base64.b64encode(icon.read_bytes()).decode("ascii")
    # Native Installer welcome document, with a self-contained inline image.
    # No external assets/network and no unsupported flat-PKG Finder metadata.
    content = ("<!doctype html><html><head><meta charset=\"utf-8\"></head>"
               "<body style=\"font: 13px -apple-system, Helvetica, sans-serif;\">"
               '<img src="data:image/png;base64,' + image + '" width="72" height="72" alt="Morph">'
               "<h2 style=\"font-size: 19px; margin: 12px 0 8px;\">Morph 1.1.0</h2>"
               "<p>Create one playable sound from two local recordings. Choose VST3, Audio Unit, or both.</p>"
               "<p>Close your DAW before installing. The original Morph 1.0 and your presets stay in place.</p>"
               "<p>If you used an earlier development build, move its bundle outside all plug-in scan folders before continuing.</p>"
               "</body></html>")
    (root / "welcome.html").write_text(content, encoding="ascii")
    icon.unlink()


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("vst3","au","destination"): parser.add_argument(name, type=Path)
    args=parser.parse_args()
    bundles={"vst3":args.vst3,"au":args.au}
    for kind,bundle in bundles.items(): validate(bundle,kind)
    args.destination.mkdir(parents=True, exist_ok=True)
    target=args.destination/f"morph-{VERSION}-macos-arm64.pkg"
    check(not target.exists(), f"Refusing overwrite: {target}")
    with tempfile.TemporaryDirectory(dir=args.destination) as tmp:
        tmp=Path(tmp).resolve()
        expected={}
        for kind,bundle in bundles.items():
            dest=Path("Library/Audio/Plug-Ins")/KINDS[kind][0]/bundle.name
            stage=tmp/kind
            (stage/dest).parent.mkdir(parents=True)
            run("ditto","--norsrc","--noextattr",bundle,stage/dest)
            docs=stage/"Library/Documentation/QenTerra/Morph 1.1"/kind
            docs.mkdir(parents=True)
            for path in ["LICENSE","THIRD_PARTY_NOTICES.md","docs/instrument-manual.md"]:
                shutil.copyfile(ROOT/path,docs/Path(path).name)
            shutil.copytree(ROOT/"docs/licenses",docs/"docs/licenses")
            expected[kind]=inventory(stage)
            plist=tmp/f"{kind}.plist"
            run("pkgbuild","--analyze","--root",stage,plist)
            rows=plistlib.loads(plist.read_bytes())
            check(len(rows)==1 and rows[0]["RootRelativeBundlePath"]==str(dest),"Unexpected component")
            rows[0].update(BundleIsRelocatable=False,BundleHasStrictIdentifier=True,
                           BundleIsVersionChecked=False,BundleOverwriteAction="upgrade")
            plist.write_bytes(plistlib.dumps(rows))
            run("pkgbuild","--root",stage,"--component-plist",plist,"--identifier",f"{ID}.{kind}",
                "--version",VERSION,"--install-location","/","--ownership","recommended",tmp/f"{kind}.pkg")
        dist=tmp/"distribution.xml"
        dist.write_text((Path(__file__).parent/"distribution.xml").read_text())
        result=tmp/"product.pkg"
        resources=tmp/"resources"
        welcome_resources(resources)
        run("productbuild","--distribution",dist,"--package-path",tmp,"--resources",resources,result)
        extracted=tmp/"extracted"
        run("pkgutil","--expand-full",result,extracted)
        check(len(list(extracted.rglob("PackageInfo")))==2,"Wrong number of receipts")
        check((extracted/"Resources/welcome.html").read_bytes()==(resources/"welcome.html").read_bytes(), "Welcome artwork missing or altered")
        for kind,bundle in bundles.items():
            unit=extracted/f"{kind}.pkg"
            info=ET.parse(unit/"PackageInfo").getroot()
            check(info.get("identifier")==f"{ID}.{kind}" and info.get("version")==VERSION
                  and info.get("install-location")=="/" and info.find("scripts") is None
                  and not (unit/"Scripts").exists(),"Unexpected receipt or installer script")
            check(info.find("relocate/bundle") is None and info.find("strict-identifier/bundle") is not None
                  and info.find("upgrade-bundle/bundle") is not None, "Install could relocate")
            check(inventory(unit/"Payload")==expected[kind],"Extracted files differ")
            validate(unit/"Payload/Library/Audio/Plug-Ins"/KINDS[kind][0]/bundle.name,kind)
        os.link(result,target)
    print(hashlib.sha256(target.read_bytes()).hexdigest(),target,sep="  ")


if __name__=="__main__":
    main()
