#!/usr/bin/env python3
"""Package one coherent, content-addressed Morph website revision for Pages."""
from argparse import ArgumentParser
from hashlib import sha256
from html.parser import HTMLParser
from io import BytesIO
from pathlib import Path, PurePosixPath
import json
import re
import subprocess
import tarfile
from urllib.parse import unquote, urlsplit, urlunsplit

ROOT = Path(__file__).resolve().parents[1]
PREFIX = "revision"
ALLOWED = {".html", ".css", ".js", ".mjs", ".svg", ".png", ".webp", ".ico", ".woff2", ".txt"}
ATTR = re.compile(r"(?P<key>\b(?:src|href|srcset)\s*=\s*)(?P<quote>['\"])(?P<value>.*?)(?P=quote)", re.I | re.S)


def valid_name(name):
    p = PurePosixPath(name)
    if (p.is_absolute() or p.as_posix() != name or not p.parts
            or any(part in ('', '.', '..') or part.startswith('.') for part in p.parts)
            or p.parts[0] == PREFIX or p.suffix not in ALLOWED):
        raise ValueError(f"Invalid website asset: {name}")
    return name


def source_files(directory):
    files = {}
    for path in sorted(directory.rglob('*')):
        if path.is_symlink():
            raise ValueError(f"Symlink in site: {path.name}")
        if path.is_file():
            files[valid_name(path.relative_to(directory).as_posix())] = path.read_bytes()
    if 'index.html' not in files:
        raise ValueError('Missing website/index.html')
    return files


def fingerprint(files):
    digest = sha256(b'morph-website-revision-v1\0')
    for name, data in sorted(files.items()):
        key = valid_name(name).encode('utf-8')
        digest.update(len(key).to_bytes(4, 'big')); digest.update(key)
        digest.update(len(data).to_bytes(8, 'big')); digest.update(data)
    return digest.hexdigest()


def local_reference(value, files, revision):
    parsed = urlsplit(value)
    if parsed.scheme or parsed.netloc or not parsed.path:
        return value  # Canonical/other external links, fragment links and data URLs.
    if parsed.path.startswith('/'):
        raise ValueError(f'Absolute local resource is not revision-safe: {value}')
    name = unquote(parsed.path.removeprefix('./'))
    valid_name(name)
    if name not in files:
        raise ValueError(f'Missing local resource {value}')
    return urlunsplit(('', '', f'./{PREFIX}/{revision}/{name}', parsed.query, parsed.fragment))


def metrics_index(markup, snapshot):
    if snapshot is None:
        return markup
    downloads, stars = snapshot['downloads'], snapshot['stars']
    stamp = snapshot['as_of']
    if (any(type(n) is not int or n < 0 for n in (downloads, stars))
            or not isinstance(stamp, str)
            or not re.fullmatch(r'[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2} UTC', stamp)):
        raise ValueError('Invalid GitHub metrics snapshot')
    # Only replace our three explicit, unique slots; do not interpolate API markup.
    tokens = {
        'class="product-metrics"':
            f'class="product-metrics" data-release-counts="{downloads}:{stars}"',
        '<span data-metric="downloads">Downloads</span>':
            f'<span data-metric="downloads" title="GitHub snapshot: {stamp}">{downloads:,} download{"s" if downloads != 1 else ""}</span>',
        '<span data-metric="stars">GitHub stars</span>':
            f'<span data-metric="stars" title="GitHub snapshot: {stamp}">{stars:,} GitHub star{"s" if stars != 1 else ""}</span>',
    }
    for original, replacement in tokens.items():
        if markup.count(original) != 1:
            raise ValueError('Missing or duplicated GitHub activity slot')
        markup = markup.replace(original, replacement)
    return markup


def rewrite_index(files, revision, metrics=None):
    def replace(match):
        value = match['value']
        if match['key'].strip().lower().startswith('srcset'):
            # Standard quoted srcset candidates. Data URLs with commas are
            # deliberately not accepted here: a local revision is simpler.
            entries = []
            for candidate in value.split(','):
                words = candidate.strip().split(maxsplit=1)
                if not words:
                    raise ValueError('Empty srcset candidate')
                words[0] = local_reference(words[0], files, revision)
                entries.append(' '.join(words))
            value = ', '.join(entries)
        else:
            value = local_reference(value, files, revision)
        return match['key'] + match['quote'] + value + match['quote']
    return metrics_index(ATTR.sub(replace, files['index.html'].decode('utf-8')), metrics).encode('utf-8')


class VerifyMarkup(HTMLParser):
    def __init__(self, files, revision):
        super().__init__(convert_charrefs=True)
        self.files, self.prefix = files, f'./{PREFIX}/{revision}/'
        self.direct = 0

    def handle_starttag(self, tag, attrs):
        for key, value in attrs:
            if key not in ('src', 'href', 'srcset') or value is None:
                continue
            values = [part.strip().split()[0] for part in value.split(',')] if key == 'srcset' else [value]
            for item in values:
                parsed = urlsplit(item)
                if parsed.scheme or parsed.netloc or not parsed.path:
                    continue
                if not parsed.path.startswith(self.prefix) or unquote(parsed.path[len(self.prefix):]) not in self.files:
                    raise ValueError(f'Unversioned or missing local URL in generated index: {item}')
                self.direct += 1


def git_files(repo, commit):
    data = subprocess.check_output(['git', 'archive', '--format=tar', commit, 'website'], cwd=repo)
    files = {}
    with tarfile.open(fileobj=BytesIO(data), mode='r:') as archive:
        for member in archive:
            if member.isdir():
                continue
            if not member.isfile() or not member.name.startswith('website/'):
                raise ValueError('Unexpected historical website archive entry')
            name = valid_name(member.name.removeprefix('website/'))
            files[name] = archive.extractfile(member).read()
    if 'index.html' not in files:
        raise ValueError('Historical website has no index')
    return files


def recent_revisions(repo, current, limit=3):
    """Keep up to three prior versioned sites for old cached HTML in flight.

    Never revive pre-versioning or private work. Git first-parent history is
    the public source; only commits already using this packager qualify.
    """
    revisions = {}
    commits = subprocess.check_output(['git', 'log', '--first-parent', '--max-count=12', '--format=%H',
                                       '--', 'website', 'scripts/build-website.py'], cwd=repo, text=True).splitlines()
    for commit in commits:
        if subprocess.run(['git', 'cat-file', '-e', f'{commit}:scripts/build-website.py'], cwd=repo,
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode:
            continue
        files = git_files(repo, commit)
        revision = fingerprint(files)
        if revision != current and revision not in revisions:
            revisions[revision] = files
            if len(revisions) == limit:
                break
    return revisions


def verify_package(output, current, revisions, metrics=None):
    if {p.name for p in output.iterdir()} != {'index.html', PREFIX}:
        raise ValueError('Unexpected root alias in packaged site')
    if {p.name for p in (output / PREFIX).iterdir()} != set(revisions):
        raise ValueError('Unexpected revision directory')
    for revision, files in revisions.items():
        actual = source_files(output / PREFIX / revision)
        if actual != files or fingerprint(actual) != revision:
            raise ValueError(f'Asset bytes differ from revision {revision}')
    index = (output / 'index.html').read_bytes()
    if index != rewrite_index(revisions[current], current, metrics):
        raise ValueError('Root index differs from the current revision')
    parser = VerifyMarkup(revisions[current], current)
    parser.feed(index.decode('utf-8'))
    if not parser.direct:
        raise ValueError('No versioned entry assets in packaged index')
    return parser.direct


def build(source, output, previous=None, metrics=None):
    files = source_files(source)
    current = fingerprint(files)
    revisions = {current: files, **(previous or {})}
    if output.exists() and (not output.is_dir() or output.is_symlink() or any(output.iterdir())):
        raise ValueError('Build output must be a new or empty directory')
    output.mkdir(parents=True, exist_ok=True)
    for revision, snapshot in revisions.items():
        if fingerprint(snapshot) != revision:
            raise ValueError('Invalid revision fingerprint')
        for name, data in snapshot.items():
            target = output / PREFIX / revision / valid_name(name)
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
    (output / 'index.html').write_bytes(rewrite_index(files, current, metrics))
    direct = verify_package(output, current, revisions, metrics)
    return current, direct, len(revisions)


def main():
    ap = ArgumentParser(description=__doc__)
    ap.add_argument('--output', type=Path, required=True)
    ap.add_argument('--retain-recent', action='store_true', help='Retain up to three recent already-versioned public snapshots')
    ap.add_argument('--metrics', type=Path, help='Validated numeric release activity snapshot for the root HTML')
    args = ap.parse_args()
    source = ROOT / 'website'
    output = args.output.resolve()
    if output == source or output.is_relative_to(source) or source.is_relative_to(output):
        ap.error('Output must be separate from website source')
    files = source_files(source)
    previous = recent_revisions(ROOT, fingerprint(files)) if args.retain_recent else {}
    current, direct, count = build(source, output, previous, json.loads(args.metrics.read_text()) if args.metrics else None)
    print(f'Packaged coherent website revision {current} ({direct} entry URLs, {count} immutable revision(s)).')


if __name__ == '__main__':
    main()
