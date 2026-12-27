"""Public GitHub snapshot, display and failure boundaries without a network."""
import importlib.util
from pathlib import Path
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]


def script(name):
    spec = importlib.util.spec_from_file_location(name, ROOT / f"scripts/{name}.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


metrics = script("website-metrics")
build = script("build-website")


class MetricsTest(unittest.TestCase):
    def test_only_published_binaries_and_real_zero(self):
        def fake(endpoint, pages=False):
            if not endpoint:
                return {"stargazers_count": 0}
            if endpoint.startswith("/releases?"):
                return [dict(id=i, draft=d, prerelease=p, published_at=t) for i, d, p, t in [
                    (1, False, False, "2026"), (2, True, False, None),
                    (3, False, True, "2026"), (4, False, False, "2027")]]
            self.assertTrue(pages)
            self.assertTrue(any(f"/{i}/assets?" in endpoint for i in [1, 4]))
            return [dict(name="morph-1.0.0-" + suffix, download_count=n, state=state) for suffix,n,state in [
                ("macos-arm64.pkg",19,"uploaded"), ("plugins-macos-arm64.pkg",2,"uploaded"),
                ("windows-x64-setup.exe",3,"uploaded"), ("windows-x64.zip",1,"uploaded"),
                ("windows-x64-source.tar.gz",100,"uploaded"), ("windows-x64-source.zip",65,"uploaded"),
                ("windows-x64-setup.exe.sha256",20,"uploaded"), ("windows-x64.zip",18,"starter")]]
        self.assertEqual(metrics.collect(fake), (50, 0))

    def test_incomplete_or_failed_api_cannot_produce_a_snapshot(self):
        for invalid in [None, False, -1, "0"]:
            with self.assertRaises(ValueError):
                metrics.collect(lambda _: {"stargazers_count": invalid})
        def interrupted(endpoint, pages=False):
            if not endpoint:
                return {"stargazers_count": 7}
            raise OSError("rate limited")
        with self.assertRaises(OSError):
            metrics.collect(interrupted)

    def test_format_output_and_keep_asset_hashes_stable(self):
        files = build.source_files(ROOT / "website")
        revision = build.fingerprint(files)
        self.assertIn(b'>Downloads</span>', build.rewrite_index(files, revision))
        stamp = "2026-12-26 22:50 UTC"
        for downloads,stars in [(1234,1), (1,0)]:
            snapshot = dict(downloads=downloads, stars=stars, as_of=stamp)
            with tempfile.TemporaryDirectory() as temp:
                pkg = Path(temp)/"site"
                current,_,_ = build.build(ROOT/"website",pkg,metrics=snapshot)
                self.assertEqual(current, revision)
                html=(pkg/"index.html").read_text()
                self.assertIn(f'<span data-metric="downloads">{downloads:,}</span>',html)
                self.assertIn(f'<span data-metric="stars">{stars:,}</span>',html)
                self.assertNotRegex(html, r'data-metric="downloads">[^<]*download')
                self.assertNotRegex(html, r'data-metric="stars">[^<]*star')
                self.assertIn(f'data-release-counts="{downloads}:{stars}"',html)
                self.assertIn('href="https://qenterra.com/"',html)
                self.assertNotIn('href="https://x.com/qenterra/"',html)
                self.assertNotIn('product-social',html)
                self.assertIn('href="https://github.com/qenterra/morph" aria-label="GitHub stars" data-tip-en="GitHub stars"',html)
                self.assertEqual(build.source_files(pkg/"revision"/revision),files)
        for key,value in [("stars",None),("downloads",-1),("as_of",'" onclick="')]:
            with self.assertRaises(ValueError):
                build.rewrite_index(files, revision, dict(snapshot, **{key:value}))


if __name__ == "__main__":
    unittest.main()
