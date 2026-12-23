# Contributing to TorMapped

Contributions are accepted under the MIT licence in `LICENSE` (inbound = outbound). No copyright assignment and no contributor licence agreement is required.

This is a small proof of concept. Changes that keep it minimal, reproducible and honest about what was measured are preferred.

## Scope

The repository contains Windows x64 and x86 PoCs (`poc64.exe`, `poc32.exe`) that map an embedded `tor.exe` into their own process and the documentation that explains them.

Useful contributions include fixes to `poc/poc64.c`, `poc/poc32.c` and `poc/build.sh`, corrections to the documentation, and test results from another Windows 11 machine (x64 or 32-bit/WOW64). Do not add `tor.exe` itself, build outputs, or unrelated binaries.

## Issues and pull requests

- Open an issue for a build or runtime problem, with the Windows version, the target architecture (x64 or x86), `gcc --version` (`i686-w64-mingw32-gcc --version` for x86), the `tor.exe` version and SHA-256, the command you ran, the full output, and what you expected.
- Keep a pull request to one change, and explain what it does and why. Update `README.md`, the relevant file in `docs/`, and `CHANGELOG.md` when usage or behaviour changes.
- Remove host-specific paths and usernames from logs before attaching them.
- Sign-off is optional: `git commit -s` (Developer Certificate of Origin 1.1, <https://developercertificate.org>) is welcome but not required.

## Style

- C is C11 except `poc/poc64.c` and `poc/poc32.c`, which use C23 `#embed` for the embedded image. Match the surrounding style and compile with `-Wall -Wextra` without new warnings.
- Documentation uses British spelling (`licence`, `behaviour`, `initialise`, `normalise`), plain professional prose, tables where they help, and no emoji. Keep hashes, sizes and line references accurate, and use repository-relative or neutral paths.
- Markdown is linted with markdownlint-cli2 (`npx markdownlint-cli2 "**/*.md"`); the rules are in `.markdownlint.json`.
- Do not add a build dependency or third-party code without discussing it in an issue first.

## Testing

The loaders run on Windows only. On Windows 11 x64 with git-bash and MSYS2 MinGW-w64 gcc 16.2 on `PATH`, plus the i686 toolchain (`mingw-w64-i686-gcc`, exposed as `i686-w64-mingw32-gcc`) for the 32-bit build:

```sh
cd poc
sh build.sh
mkdir -p rundir && cp poc64.exe rundir/   # or poc32.exe
cd rundir
./poc64.exe                               # or ./poc32.exe
```

`build.sh` with no arguments downloads the latest stable Tor Expert Bundles for x86_64 and i686 from `dist.torproject.org`, verifies each SHA-256 against that version's `sha256sums-signed-build.txt` and embeds each `tor/tor.exe`; `sh build.sh x64` or `sh build.sh x86` builds one architecture. `TOR_VERSION=16.0.4 sh build.sh` pins a version; a local `tor.exe` may be passed as the second argument: `sh build.sh x64 /path/to/tor.exe` (or `x86`).

In a second terminal, run the five checks in the [Verification](README.md#verification) section of the README for whichever executable you built. A change to either loader should build without warnings and still reach `Bootstrapped 100% (done): Done` with the listener on the chosen port owned by `poc64.exe` or `poc32.exe`, no `tor.exe` process or file, and a `{"IsTor":true,...}` response from `check.torproject.org`. If you cannot test on Windows, say so in the pull request.
