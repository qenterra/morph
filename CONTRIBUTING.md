# Contributing

Focused bug fixes, tests, documentation corrections, and well-scoped improvements are welcome.

## Before opening an issue

1. Search existing issues and documentation.
2. Reproduce the problem on a supported version.
3. Remove credentials, personal paths, private data, copyrighted fixtures, and unrelated logs.
4. Use the issue form that matches the request. Report vulnerabilities through `SECURITY.md`, never a public issue.

## Development setup

```sh
git clone https://github.com/QenTerra/morph.git
cd morph
```

Follow the [platform-specific build guide](docs/development.md) to configure an out-of-tree build.

Requirements: An Apple silicon Mac or x64 Windows PC, an appropriate C++20 toolchain and a compatible VST3 or AU host for testing.

## Required checks

```sh
python3 scripts/qenterra-repository-check.py audit --root .
git diff --check
```

The governance check inspects repository files only. Run the [native tests](docs/testing.md) after changing DSP, file I/O or the editor.

## Branches and commits

- Create `qenterra/<short-kebab-purpose>` from the current `main`.
- Use Conventional Commit subjects with an allowed type and optional lowercase scope.
- Write in English unless the project explicitly selects another language. Use an imperative description, no trailing period, and at most 72 characters for the complete subject; for example, `fix(parser): reject an empty configuration`.
- Explain why in the optional body. Mark incompatible changes with `!` or a `BREAKING CHANGE:` footer, and always include actionable migration guidance in the footer.
- Keep one coherent outcome per commit and pull request.
- Remove fixup, squash, WIP, and checkpoint commits before review.

## Pull requests

Use a Conventional Commit title. Keep the template's section order and describe the final diff: purpose, scope, verification, evidence, risk and recovery, documentation and release, then checklist. Complete required fields; explain inapplicable items briefly. Use concrete outcomes, sentence case, and ordinary Markdown without emoji headings or generic praise.

Review comments state the condition, location, consequence, and requested change. Use a priority only for a substantiated finding; label nonblocking suggestions explicitly. Resolution replies identify the repair revision and the actual verification result.

- Explain purpose, scope, verification, risk, migration, documentation, privacy/security, and release impact.
- Add a regression test when behaviour can be checked deterministically.
- Include screenshots or recordings for visible changes and identify the exact build and fixture.
- Update public documentation and changelog when users, consumers, or operators are affected.
- Do not commit generated caches, credentials, signing material, personal data, private planning, or unreviewed artifacts.

By contributing, you agree that your contribution is licensed under the repository’s declared MIT terms.
