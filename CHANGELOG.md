# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- 32-bit PoC (`poc/poc32.c`, built to `poc32.exe`) that embeds the x86 Tor 0.4.9.18 `tor.exe` from the i686 bundle and maps it with 32-bit `HIGHLOW` base relocations, the UCRT `_acmdln`/`_wcmdln` patch, the `KERNEL32!GetModuleHandleExW` IAT shim and 32-bit initial-thread TLS (`fs:[0x18]`, TLS pointer at `TEB+0x2C`); the PE32 image has no `.pdata` or exception directory, so there is no `RtlAddFunctionTable` step.
- [`NOTICE.md`](NOTICE.md) with third-party licence attribution for the Tor Expert Bundle and a Tor trademark disclaimer, linked from the README Licence section.

### Changed

- The 64-bit loader is `poc/poc64.c`, built to `poc64.exe`; `poc/build.sh` builds both `poc64.exe` and `poc32.exe` by default, `sh build.sh x64` or `sh build.sh x86` builds one, `TOR_VERSION` pins both, and a local binary path can be passed as the second argument. The x86 build needs the MSYS2 i686 compiler (`mingw-w64-i686-gcc`, `i686-w64-mingw32-gcc`).
- `poc/build.sh` resolves the latest stable Tor Expert Bundle from `dist.torproject.org` and verifies its SHA-256 against the version's `sha256sums-signed-build.txt`; `TOR_VERSION` pins a version and a local `tor.exe` path still works.
- Documentation and diagrams describe the tool as running Tor rather than `tor.exe`.
- README, `docs/HOW-IT-WORKS.md`, the pipeline diagram and the contributor templates cover both architectures; the x86 image layout and its computed numbers sit alongside the x64 recorded run.
- README restructured: How it works leads, the Result and Keywords sections were folded into Verification and the GitHub topics.
- `.markdownlint.json` added with the markdownlint settings for the documentation; `CONTRIBUTING.md` names the lint command. A `Scope and responsible use` section was added to the README.

## [0.1.0] - 2026-12-22

### Added

- Minimal Windows x64 loader (`poc/poc64.c`) that embeds the x64 Tor 0.4.9.18 `tor.exe` image raw with C23 `#embed`, maps it at a random base, applies relocations, resolves imports, patches the UCRT command-line globals, substitutes the `KERNEL32!GetModuleHandleExW` IAT slot, registers the `.pdata` exception table, sets up TLS and calls the entry point.
- Build script (`poc/build.sh`) for MSYS2 MinGW-w64 gcc 16.2 that downloads the official Tor Expert Bundle, verifies its SHA-256 and embeds `tor/tor.exe`; a local `tor.exe` path may be passed instead.
- Documentation: `README.md`, `docs/HOW-IT-WORKS.md`, and the banner and pipeline diagram in `docs/images/`.
- Repository files: `CONTRIBUTING.md`, `CODE_OF_CONDUCT.md`, `CHANGELOG.md`, `CITATION.cff`, `.gitattributes`, `.editorconfig`, `.gitignore` and GitHub issue and pull-request templates.
