"""Portable checks of the Windows installer input contract; these do not run Windows."""
import json
from pathlib import Path
import tempfile
import unittest

import build


class Packaging(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.bundle = self.root / build.BUNDLE
        self.binary = self.bundle / build.EXE
        self.manifest = self.bundle / build.MANIFEST
        self.binary.parent.mkdir(parents=True)
        self.manifest.parent.mkdir(parents=True)
        # Header fixture only; not a runnable VST3.
        self.binary.write_bytes(b"MZ" + bytes(58) + (64).to_bytes(4, "little") + b"PE\0\0\x64\x86")
        self.info = {
            "Name": "Morph 1.1", "Version": "1.1.0", "Factory Info": {"Vendor": "QenTerra"},
            "Classes": [{
                "Category": kind, "CID": cid, "Vendor": "QenTerra", "Name": "Morph",
                "Version": "1.1.0", "Sub Categories": ["Instrument", "Synth"],
            } for kind, cid in build.CIDS.items()],
        }
        self.update()

    def update(self):
        self.manifest.write_text(json.dumps(self.info)[:-1] + ",}", encoding="utf-8")

    def test_scoped_manifest(self):
        build.write_payload(self.bundle, self.root)
        install = (self.root / "install.nsh").read_text(encoding="utf-8-sig")
        remove = (self.root / "uninstall.nsh").read_text(encoding="utf-8-sig")
        guards = (self.root / "guard.nsh").read_text(encoding="utf-8-sig")
        for path in (build.EXE, build.MANIFEST):
            dest = "${PLUGIN}\\" + str(path).replace("/", "\\")
            self.assertIn(f'!insertmacro DeleteOwned "{dest}"', remove)
            self.assertIn(f'!insertmacro CheckDestination "{dest}"', guards)
        self.assertIn('File "/oname=Morph 1.1.vst3"',install)
        self.assertIn('File "/oname=nsis.txt"',install)
        self.assertNotIn("RMDir /r", remove)
        self.assertNotIn("Morph Instrument.vst3", install)

    def test_reject_effect(self):
        self.info["Classes"][0]["CID"] = "ABCDEF019182FAEB51656E74516D3031"
        self.update()
        with self.assertRaisesRegex(ValueError, "identity"):
            build.validate_bundle(self.bundle)

    def test_reject_preview(self):
        self.info["Classes"][1]["Name"] = "Morph Instrument"
        self.update()
        with self.assertRaisesRegex(ValueError, "metadata"):
            build.validate_bundle(self.bundle)

    def test_wrong_architecture(self):
        self.binary.write_bytes(self.binary.read_bytes()[:-2] + b"\x64\xaa")
        with self.assertRaisesRegex(ValueError, "x64"):
            build.validate_bundle(self.bundle)

    def test_missing_resource(self):
        self.manifest.unlink()
        with self.assertRaisesRegex(ValueError, "contents"):
            build.validate_bundle(self.bundle)

    def test_extra_file(self):
        (self.bundle / "private.wav").touch()
        with self.assertRaisesRegex(ValueError, "contents"):
            build.validate_bundle(self.bundle)

    def test_refuse_source_with_dollar(self):
        with self.assertRaisesRegex(ValueError, "dollar"):
            build.nsis_literal(Path("folder-$name"))

    def test_uninstaller_and_legacy_boundaries(self):
        nsi = (build.HERE / "setup.nsi").read_text()
        self.assertIn('VST3\\Morph 1.1.vst3"', nsi)
        self.assertIn('!insertmacro RefusePreview "$LOCALAPPDATA\\Programs\\Common\\VST3"', nsi)
        self.assertIn('!insertmacro RefusePreview "$COMMONFILES64\\VST3"', nsi)
        self.assertIn("QenTerra.Morph.Instrument.VST3.x64", nsi)
        self.assertNotIn("QenTerra.Morph.VST3.x64", nsi)
        self.assertNotIn("$INSTDIR", nsi)
        self.assertNotIn("RMDir /r", nsi)


if __name__ == "__main__":
    unittest.main()
