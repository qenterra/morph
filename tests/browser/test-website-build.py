#!/usr/bin/env python3
"""Coherence and failure-closed tests for the static deployment packager."""
import importlib.util
from pathlib import Path
import tempfile
import unittest
import sys

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('website_build', ROOT / 'scripts/build-website.py')
pack = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pack)


class BuildTest(unittest.TestCase):
    def test_exact_site_and_every_direct_asset(self):
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / 'published'
            revision, direct, count = pack.build(ROOT / 'website', output)
            files = pack.source_files(ROOT / 'website')
            self.assertEqual(revision, pack.fingerprint(files))
            self.assertGreaterEqual(direct, 9)
            self.assertEqual(count, 1)
            self.assertEqual(pack.source_files(output / 'revision' / revision), files)
            self.assertFalse((output / 'styles.css').exists())
            self.assertEqual(pack.verify_package(output, revision, {revision:files}), direct)
            for name in ['instrument/morph-instrument.js', 'dsp/morph-client.js', 'dsp/morph-worker.js', 'styles.css']:
                self.assertEqual((output/'revision'/revision/name).read_bytes(), files[name])
            # Altering even a nested worker must replace every entry namespace.
            changed = dict(files)
            changed['dsp/morph-worker.js'] += b'\n// revision test\n'
            new = pack.fingerprint(changed)
            self.assertNotEqual(new, revision)
            self.assertIn(f'./revision/{new}/instrument/morph-instrument.js'.encode(), pack.rewrite_index(changed, new))
            target = output / 'revision' / revision / 'styles.css'
            target.write_bytes(b'old cached style')
            with self.assertRaisesRegex(ValueError, 'Asset bytes differ'):
                pack.verify_package(output, revision, {revision:files})

    def test_retained_namespace_is_not_a_fallback(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / 'source'; source.mkdir()
            (source/'index.html').write_text('<link href="./styles.css" rel="stylesheet"><script src="./entry.js"></script>')
            (source/'styles.css').write_text('body { margin: 0 }')
            (source/'entry.js').write_text('import "./child.js";')
            (source/'child.js').write_text('export const value = 1;')
            old = pack.source_files(source); oldrev = pack.fingerprint(old)
            (source/'child.js').write_text('export const value = 2;')
            output = Path(temp)/'published'; new, _, count = pack.build(source, output, {oldrev:old})
            self.assertNotEqual(oldrev,new); self.assertEqual(count,2)
            self.assertNotIn(oldrev.encode(), (output/'index.html').read_bytes())
            self.assertEqual((output/'revision'/oldrev/'child.js').read_bytes(), old['child.js'])
            self.assertEqual(pack.source_files(output/'revision'/new), pack.source_files(source))
            self.assertFalse((output/'entry.js').exists())
            with self.assertRaisesRegex(ValueError, 'new or empty'):
                pack.build(source,output)

    def test_fail_closed_missing_paths_and_non_public_files(self):
        for reference in ['../private.js', '/entry.js', './missing.js']:
            files = {'index.html':f'<script src="{reference}"></script>'.encode()}
            with self.subTest(reference=reference), self.assertRaises(ValueError):
                pack.rewrite_index(files,pack.fingerprint(files))
        with self.assertRaises(ValueError):
            pack.fingerprint({'index.html':b'x', 'private.wav':b'not published'})


if __name__ == '__main__':
    unittest.main()
