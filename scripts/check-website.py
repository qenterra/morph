#!/usr/bin/env python3
"""Check the self-hosted site and its explicitly authorized playback-only network boundary."""
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import urlparse
import hashlib
import json
import re
import sys

ROOT = Path(__file__).resolve().parents[1] / "website"
ERRORS = []
PUBLISHABLE = {".html", ".css", ".js", ".mjs", ".svg", ".png", ".webp", ".ico", ".woff2", ".txt"}

# Only the byte-verified, unmodified official Hls.js artifact may contain
# network loader implementations. All other app scripts remain network-API-free.
PINNED_STREAM_MODULE = {
    "comparisons/vendor/hls-light-1-7-5.mjs":
        "963b9f6d1ada1a71db6b57eaa548c1b71f48a4c249940b2a0b487b1f668c98ba",
}
MUX_PLAYBACK_HOSTS = {"https://stream.mux.com", "https://*.edgemv.mux.com"}

def reject(reason):
    ERRORS.append(reason)

def asset(value, owner):
    # Data URLs may contain small visual images; playback blob URLs are runtime only.
    if value.startswith("data:image/"):
        return
    parsed = urlparse(value)
    if parsed.scheme or parsed.netloc or value.startswith("/"):
        reject(f"{owner}: non-relative resource: {parsed.path}")
        return
    local = (owner.parent / parsed.path).resolve()
    if not local.is_relative_to(ROOT) or not local.is_file():
        reject(f"{owner}: missing or out-of-root resource: {value}")

class Markup(HTMLParser):
    def __init__(self, owner):
        super().__init__(convert_charrefs=True)
        self.owner = owner
        self.csp = None

    def handle_starttag(self, tag, raw_attrs):
        attrs = dict(raw_attrs)
        if tag in {"iframe", "embed", "object", "base", "form"}:
            reject(f"{self.owner}: forbidden element <{tag}>")
        for key in attrs:
            if key.lower().startswith("on"):
                reject(f"{self.owner}: inline event handler")
        if "style" in attrs or tag == "style":
            reject(f"{self.owner}: inline style")
        if tag == "script" and "src" not in attrs:
            reject(f"{self.owner}: inline script")
        if tag in {"script", "img", "source", "audio", "video"} and attrs.get("src"):
            asset(attrs["src"], self.owner)
        if tag in {"audio", "video"} and "autoplay" in attrs:
            reject(f"{self.owner}: autoplay")
        if tag == "link" and attrs.get("href") and set(attrs.get("rel", "").split()) & {"stylesheet", "icon", "preload", "modulepreload"}:
            asset(attrs["href"], self.owner)
        if tag == "meta" and attrs.get("http-equiv", "").lower() == "content-security-policy":
            self.csp = attrs.get("content", "")
        if "srcset" in attrs and attrs["srcset"]:
            for candidate in attrs["srcset"].split(","):
                asset(candidate.strip().split()[0], self.owner)

if not (ROOT / "index.html").is_file():
    reject("Missing website/index.html")

count = 0
for path in sorted(ROOT.rglob("*")):
    if path.is_symlink():
        reject(f"Symbolic link in website: {path.relative_to(ROOT)}")
        continue
    if not path.is_file():
        continue
    count += 1
    relative = path.relative_to(ROOT)
    if path.suffix not in PUBLISHABLE or any(part.startswith(".") for part in relative.parts):
        reject(f"Unexpected public artifact: {relative}")
        continue
    if path.suffix == ".html":
        parser = Markup(path)
        parser.feed(path.read_text(encoding="utf-8"))
        directives = {}
        for clause in (parser.csp or "").split(";"):
            words = clause.strip().split()
            if words:
                if words[0] in directives:
                    reject(f'{relative}: duplicate CSP directive {words[0]}')
                directives[words[0]] = set(words[1:])
        for name in ("default-src", "object-src", "base-uri", "form-action"):
            if directives.get(name) != {"'none'"}:
                reject(f"{relative}: CSP requires {name} 'none'")
        for name in ("script-src", "style-src", "worker-src", "font-src"):
            if directives.get(name) != {"'self'"}:
                reject(f"{relative}: CSP requires {name} 'self'")
        # Only the verified Mux playback endpoint and delivery CDN suffix.
        # Do not enable analytics, uploads, remote scripts or unrelated
        # network origins. Reverify if Mux changes its delivery domains.
        if directives.get("connect-src") != MUX_PLAYBACK_HOSTS:
            reject(f"{relative}: CSP must restrict network connections to Mux delivery")
        if directives.get("media-src") != {"'self'", "blob:"} | MUX_PLAYBACK_HOSTS:
            reject(f"{relative}: CSP must permit local blob and Mux playback only")
        if directives.get("img-src") != {"'self'", "data:"}:
            reject(f"{relative}: CSP must not permit remote image beacons")
        expected = {"default-src", "object-src", "base-uri", "form-action",
                    "script-src", "style-src", "worker-src", "font-src",
                    "img-src", "connect-src", "media-src"}
        if set(directives) != expected:
            reject(f"{relative}: unexpected or missing CSP directives")
    if path.suffix == ".css":
        contents = path.read_text(encoding="utf-8")
        if re.search(r"@import\b", contents, re.I):
            reject(f"{relative}: unexpected stylesheet import")
        for match in re.finditer(r"url\(\s*['\"]?([^)'\"]+)['\"]?\s*\)", contents):
            asset(match.group(1).strip(), path)
    if path.suffix in {".js", ".mjs"}:
        pinned_hash = PINNED_STREAM_MODULE.get(relative.as_posix())
        if pinned_hash is not None:
            if hashlib.sha256(path.read_bytes()).hexdigest() != pinned_hash:
                reject(f"{relative}: vendored Hls.js SHA-256 differs from approved upstream")
            continue
        if path.suffix == ".mjs":
            reject(f"{relative}: unapproved executable module")
        contents = path.read_text(encoding="utf-8")
        if re.search(r"\b(?:fetch|XMLHttpRequest|WebSocket|EventSource|sendBeacon)\s*\(", contents):
            reject(f"{relative}: network API invocation")
        if re.search(r"\b(?:localStorage|sessionStorage|indexedDB)\b", contents):
            reject(f"{relative}: persistent browser storage")
        # No raw media downloads, analytics endpoints or other external
        # resources may be introduced in first-party script.
        for url in re.findall(r"https?://[^\s'\"<>]+", contents):
            if url not in {"https://stream.mux.com/", "http://www.w3.org/2000/svg"}:
                reject(f"{relative}: unexpected external URL in first-party script")

for name in PINNED_STREAM_MODULE:
    if not (ROOT / name).is_file():
        reject(f"Missing pinned streaming module: {name}")
for name, digest in {
    "comparisons/vendor/hls-js-license.txt": "ca8773cf798c7ed997d4dd7c8e23c348699f8d5b7462636694cc14de6cda12db",
    "comparisons/vendor/apache-2-0-license.txt": "cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30",
    "comparisons/vendor/source-notice.txt": "6595940af6d4b27f87d7a30205bf6a1574284a7506aec380ba6792d382201169",
}.items():
    path = ROOT / name
    if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        reject(f"Missing or changed Hls.js licensing/provenance file: {name}")

# These are public playback identifiers for the six reviewed comparison tracks,
# not credentials, upload URLs or links to any static rendition.
APPROVED_PLAYBACK_IDS = (
    'THdg01xkL01tLiTrxrwR3fsX7cpofNz008tNtSb7lZ00REQ',
    'a200sqn1AN01sFde98ItowikfX5OXmJ00lR944xS39fsjI',
    'F202FgDggpFpML2EWV9hX01HgNLgUSQo7vint8z02Xv3Po',
    'UoKgMEFf2w2wgLBEFLlt7tEG4y8DoKCqM2lBEZ01yNSM',
    'ZH5Bmv824B22OPpe61FwaEg00rf01gx9nG00GhqB8hk5Mc',
    'zcXdlDUWWAJZfacu802w7ymUifFzvsv02w3f9yIdNVcEs',
)
mapping = ROOT / "comparisons" / "comparison-streams.js"
if not mapping.is_file():
    reject("Missing reviewed comparison stream mapping")
else:
    values = mapping.read_text(encoding="utf-8")
    ids = re.findall(r"\bplaybackId\s*:\s*['\"]([A-Za-z0-9_-]+)['\"]", values)
    labels = re.findall(r"\blabel\s*:\s*['\"]([^'\"]+)['\"]", values)
    if tuple(ids) != APPROVED_PLAYBACK_IDS or len(set(ids)) != 6:
        reject("Comparison playback IDs do not match the six approved streams")
    if labels != ["Source A (Choir)", "Source B (Vocals)", "Morph result",
                  "Source A (Cello)", "Source B (Lead)", "Morph result"]:
        reject("Comparison labels or ordering do not match the two reviewed groups")
    keys = re.findall(r"\bkey\s*:\s*['\"]([^'\"]+)['\"]", values)
    expected_keys = [f"morph-demo-{n:02d}-{role}" for n in (1, 2)
                     for role in ("source-a", "source-b", "result")]
    durations = re.findall(r"\bduration\s*:\s*([0-9.]+)", values)
    if keys != expected_keys or durations != ["30.063", "30.063", "30.072"] * 2:
        reject("Comparison waveform mapping or durations do not match approved stream ordering")

# The comparison graphics contain only six coarse 96-bin aggregate
# magnitude envelopes, never PCM, spectral coefficients or source metadata.
waveforms = ROOT / "comparisons" / "comparison-waveforms.js"
try:
    raw = waveforms.read_text(encoding="utf-8")
    match = re.fullmatch(r"\s*(?://[^\n]*\n\s*)*export const comparisonWaveforms = (\{.*\});\s*", raw, re.S)
    values = json.loads(re.sub(r',\s*}$', '}', match.group(1))) if match else None
    keys = {f"morph-demo-{n:02d}-{role}" for n in (1, 2)
            for role in ("source-a", "source-b", "result")}
    if not isinstance(values, dict) or set(values) != keys or not all(
        isinstance(bins, list) and len(bins) == 96
        and all(type(value) is int and 0 <= value <= 31 for value in bins)
        for bins in values.values()
    ):
        reject("Comparison waveforms must contain only the six approved coarse magnitude envelopes")
    elif hashlib.sha256(json.dumps(values, sort_keys=True, separators=(",", ":")).encode()).hexdigest() != (
        "882bae5c496ed662b0638cda53b3e37623ddc1e4e9afc0d44cdb70226543ba10"
    ):
        reject("Comparison waveform data differs from the six verified visual envelopes")
except (OSError, ValueError):
    reject("Missing or invalid aggregate comparison waveforms")

if ERRORS:
    print("\n".join(ERRORS), file=sys.stderr)
    sys.exit(1)
print(f"Verified {count} website files, playback-only CSP, pinned Hls.js, and no first-party network/storage APIs.")
