#!/usr/bin/env python3
"""Check that the public website is a self-contained, no-upload static artifact."""
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import urlparse
import re
import sys

ROOT = Path(__file__).resolve().parents[1] / "website"
ERRORS = []
PUBLISHABLE = {".html", ".css", ".js", ".svg", ".png", ".webp", ".ico", ".woff2", ".txt"}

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
                directives[words[0]] = set(words[1:])
        for name in ("default-src", "connect-src", "object-src", "base-uri", "form-action"):
            if directives.get(name) != {"'none'"}:
                reject(f"{relative}: CSP requires {name} 'none'")
        for name in ("script-src", "style-src", "worker-src", "font-src"):
            if directives.get(name) != {"'self'"}:
                reject(f"{relative}: CSP requires {name} 'self'")
        if "blob:" not in directives.get("media-src", set()):
            reject(f"{relative}: CSP must permit local blob playback")
    if path.suffix == ".css":
        contents = path.read_text(encoding="utf-8")
        if re.search(r"@import\b", contents, re.I):
            reject(f"{relative}: unexpected stylesheet import")
        for match in re.finditer(r"url\(\s*['\"]?([^)'\"]+)['\"]?\s*\)", contents):
            asset(match.group(1).strip(), path)
    if path.suffix == ".js":
        contents = path.read_text(encoding="utf-8")
        if re.search(r"\b(?:fetch|XMLHttpRequest|WebSocket|EventSource|sendBeacon)\s*\(", contents):
            reject(f"{relative}: network API invocation")
        if re.search(r"\b(?:localStorage|sessionStorage|indexedDB)\b", contents):
            reject(f"{relative}: persistent browser storage")

if ERRORS:
    print("\n".join(ERRORS), file=sys.stderr)
    sys.exit(1)
print(f"Verified {count} self-contained website files, restrictive CSP, and no network/storage APIs.")
