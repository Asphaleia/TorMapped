<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/banner-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="docs/images/banner-light.svg">
    <img src="docs/images/banner-light.svg" alt="TorMapped: in-memory Tor on Windows" width="100%">
  </picture>
</p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-MIT-green.svg" alt="Licence: MIT"></a>
  <img src="https://img.shields.io/badge/platform-Windows%20x64%20%7C%20x86-0078D4.svg" alt="Platform: Windows x64 | x86">
  <img src="https://img.shields.io/badge/C-C23%20%23embed-informational.svg" alt="C23 #embed">
  <img src="https://img.shields.io/badge/Tor-in%20memory-7D4698.svg" alt="Runs Tor in memory">
</p>

TorMapped is a proof-of-concept that runs Tor in memory on Windows: the Tor binary is embedded raw inside a C program, mapped into the process by hand and executed there — no Tor binary on disk, no Tor process, no Tor module. Two minimal, readable C23 loaders — `poc64.c` for 64-bit Windows and `poc32.c` for 32-bit Windows — ship with a write-up of how running Tor in memory works.

## Contents

- [How it works](#how-it-works)
- [Quick start](#quick-start)
- [Build](#build)
- [Verification](#verification)
- [Repository layout](#repository-layout)
- [Scope and responsible use](#scope-and-responsible-use)
- [Limits](#limits)
- [Licence](#licence)
- [Contributing](#contributing)

## How it works

`poc64.exe` (64-bit) and `poc32.exe` (32-bit) each carry the matching Tor binary byte-for-byte. At startup the loader copies the image into a `VirtualAlloc` allocation, applies the base relocations and fills the import table with `LoadLibraryA`/`GetProcAddress`. A manually mapped image is not in Windows' module bookkeeping, so two things a real loader would provide must be supplied by hand: the UCRT's `_acmdln`/`_wcmdln` globals are pointed at Tor's own command line (this is what its `_configure_narrow_argv` turns into `argc`/`argv`; patching only the PEB or the `GetCommandLine` APIs leaves the UCRT parsing the host's command line), and the one `KERNEL32!GetModuleHandleExW` import slot is redirected to a shim that answers OpenSSL's self-module lookup from the mapped range (otherwise `OPENSSL_init_crypto()` fails and Tor aborts in its crypto subsystem). The loaders also set per-section protections, set up initial-thread TLS and run the two TLS callbacks, then call the entry point; Tor's CRT and `main()` do the rest. The x64 loader registers the `.pdata` exception table with `RtlAddFunctionTable`; the x86 image has no `.pdata` or exception directory, so the 32-bit loader has no unwind table to register.

<p align="center">
  <img src="docs/images/flow.svg" alt="TorMapped pipeline: Embed, Map, Fix up, Run" width="100%">
</p>

The PoCs are the minimal path; [`docs/HOW-IT-WORKS.md`](docs/HOW-IT-WORKS.md) walks through the PE structures for both architectures, the mapping sequence, the failure modes and the alternatives.

## Quick start

Requirements: Windows 11 x64, git-bash, MSYS2 MinGW-w64 gcc 15 or later (tested with 16.2) on `PATH` — the x86_64 toolchain for `poc64.exe` (`gcc`) and the i686 toolchain for `poc32.exe` (`mingw-w64-i686-gcc`, command `i686-w64-mingw32-gcc`) — and network access to `dist.torproject.org` (or local copies of the two `tor.exe` files).

```sh
cd poc
sh build.sh
mkdir -p rundir && cp poc64.exe rundir/
cd rundir
./poc64.exe
```

`build.sh` with no arguments resolves the latest stable Tor Expert Bundles for both architectures (`tor-expert-bundle-windows-x86_64-<version>.tar.gz` and `tor-expert-bundle-windows-i686-<version>.tar.gz`) from `dist.torproject.org`, checks each archive against that version's `sha256sums-signed-build.txt`, extracts `tor/tor.exe` from each, embeds each and builds `poc64.exe` and `poc32.exe`, removing the temporary copies on exit. `sh build.sh x64` or `sh build.sh x86` builds just one; pin a version with `TOR_VERSION=16.0.4 sh build.sh`, or use a local binary with `sh build.sh x64 /path/to/tor.exe` (or `x86`). The x86 build needs the i686 compiler on `PATH`; an `x64`-only build does not. Copy `poc32.exe` instead of `poc64.exe` and run it the same way.

`rundir/` then contains only the executable you copied. Wait for `Bootstrapped 100% (done): Done`, then run the checks in [Verification](#verification) from a second terminal.

## Build

With no arguments `poc/build.sh` asks `https://dist.torproject.org/torbrowser/` for the newest stable version, downloads the Tor Expert Bundle for each architecture (`tor-expert-bundle-windows-x86_64-<version>.tar.gz` and `tor-expert-bundle-windows-i686-<version>.tar.gz`), verifies each SHA-256 against the `sha256sums-signed-build.txt` published for that version, extracts `tor/tor.exe` from each, places each beside its loader source for `#embed`, builds `poc64.exe` and `poc32.exe`, and removes the temporary copies. `sh build.sh x64` or `sh build.sh x86` builds one architecture; `TOR_VERSION=16.0.4 sh build.sh` pins a version; `sh build.sh x64 /path/to/tor.exe` (or `x86` with a 32-bit `tor.exe`) skips that download and uses a local file.

The x64 target uses the MSYS2 `mingw-w64-x86_64-gcc` toolchain (`gcc` 16.2 on `PATH`); the x86 target uses `mingw-w64-i686-gcc` (exposed as `i686-w64-mingw32-gcc` on `PATH`). A default two-architecture build needs both. The script also needs `curl` or `wget`, `tar`, `sha256sum` and the POSIX text utilities it uses (`awk`, `grep`, `head`, `od`, `sort`, `tail`, `tr`); git-bash supplies all of these except `wget`. The compile commands are:

```sh
gcc -std=c23 -O2 -static -Wall -Wextra -Wl,--no-insert-timestamp -o poc64.exe poc64.c
i686-w64-mingw32-gcc -std=c23 -O2 -static -Wall -Wextra -Wl,--no-insert-timestamp -o poc32.exe poc32.c
```

`-static` links each loader against `msvcrt.dll` only, leaving `ucrtbase.dll` to be loaded by Tor's imports; this is why the UCRT command-line globals still hold the host string until the loader patches them. `-Wl,--no-insert-timestamp` makes the builds reproducible.

The repository does not redistribute `tor.exe`; the Tor Expert Bundles are downloaded from the Tor Project at build time.

## Verification

With `poc64.exe` or `poc32.exe` running from `poc/rundir`, the five checks are the same for whichever executable you built; the commands below assume the host started is `poc64.exe` (use `poc32.exe` for the 32-bit build):

1. No `tor.exe` process, and only the host (`poc64.exe` or `poc32.exe`):

   ```sh
   tasklist | grep -iE '^poc(64|32)\.exe|^tor\.exe'
   ```

2. The listener on the chosen port is owned by that host's PID. With the quick-start port 19055:

   ```sh
   netstat -ano | grep ':19055' | grep LISTENING
   ```

3. The owning PID's module list has no `tor.exe`:

   ```sh
   powershell -NoProfile -Command "Get-Process -Id <pid> | Select-Object -ExpandProperty Modules"
   ```

   For `poc32.exe` the 64-bit PowerShell lists only the WOW64 layer (7 modules); run the same command from the 32-bit PowerShell to see the real list: `%SystemRoot%\SysWOW64\WindowsPowerShell\v1.0\powershell.exe -NoProfile -Command "Get-Process -Id <pid> | Select-Object -ExpandProperty Modules"`.

4. No `tor.exe` file exists in the run directory; run from the repository root, the same command shows none under the repository either:

   ```sh
   find . -iname 'tor.exe'
   ```

5. A request through Tor returns `{"IsTor":true,...}`:

   ```sh
   curl.exe --socks5-hostname 127.0.0.1:19055 https://check.torproject.org/api/ip
   ```

In the recorded run (`poc64.exe`) Tor logged its startup banner and `Bootstrapped 100% (done): Done` about three seconds after start; the host's module list held 44 modules and none was `tor.exe`; no `tor.exe` file existed in the run directory or under the repository (the full Tor binary sits verbatim inside `poc64.exe`); and `check.torproject.org` returned `{"IsTor":true,...}`. The 32-bit `poc32.exe` reached the same `Bootstrapped 100% (done): Done` under WOW64 on the same machine, with 43 modules in its list (32-bit PowerShell) and none of them `tor.exe`. A process viewer shows the host's normal modules and an anonymous allocation in place of `tor.exe`, which is consistent with the manual map.

### Tested on

| Item | Recorded run |
|------|--------------|
| OS | Windows 11 x64 (one machine) |
| Toolchain | MSYS2 MinGW-w64 gcc 16.2, x86_64 and i686 |
| Tor Expert Bundle | 16.0.4 (Tor 0.4.9.18) |
| `poc64.exe` | `Bootstrapped 100% (done): Done`, 44 modules, `IsTor:true` |
| `poc32.exe` (WOW64) | `Bootstrapped 100% (done): Done`, 43 modules, `IsTor:true`; native 32-bit Windows not tested |
| Reproducible build | `poc64.exe` SHA-256 `9e8714ea51ce7707cfbc9bb19885375e201ba24ba15d5b28b7478f08f6c4fd3e`; `poc32.exe` SHA-256 `01d334d77873a32a5352eb96b599194af75943dc6a6ae1de051a4d3bb90fc4d9` |

Dropping one loader step at a time shows which steps matter: without the UCRT command-line patch Tor silently uses its defaults, without the `GetModuleHandleExW` shim it aborts with `BUG: subsystem crypto (at 7) initialization failed`, and without relocations it dies with `SIGSEGV`. Skipping TLS setup or `RtlAddFunctionTable` still bootstrapped on x64; both are implemented for correctness, while the x86 image has no exception directory and its loader does not register one. The table in section 7 of [`docs/HOW-IT-WORKS.md`](docs/HOW-IT-WORKS.md) lists the effect of omitting each step. The omission tests were run on the x64 loader; the same three fix-ups (relocations, the UCRT command line and the `GetModuleHandleExW` IAT shim) are required for the x86 image.

## Repository layout

| Path | Contents |
|------|----------|
| [`README.md`](README.md) | Project overview, build, verification and limits. |
| [`LICENSE`](LICENSE) | MIT licence for the code and documentation in this repository. |
| [`CONTRIBUTING.md`](CONTRIBUTING.md) | Issue and pull-request guidance, style and testing. |
| [`CODE_OF_CONDUCT.md`](CODE_OF_CONDUCT.md) | Contributor Covenant 2.1. |
| [`CHANGELOG.md`](CHANGELOG.md) | Release history. |
| [`CITATION.cff`](CITATION.cff) | Citation metadata. |
| [`NOTICE.md`](NOTICE.md) | Third-party attribution and Tor trademark notice. |
| [`.gitattributes`](.gitattributes) | Line-ending and binary rules. |
| [`.gitignore`](.gitignore) | Excludes build outputs and downloaded binaries. |
| [`.editorconfig`](.editorconfig) | Editor settings. |
| [`.markdownlint.json`](.markdownlint.json) | Markdown lint settings. |
| [`.github/`](.github/) | Issue and pull-request templates. |
| [`docs/HOW-IT-WORKS.md`](docs/HOW-IT-WORKS.md) | Long-form explanation: PE image layout for x64 and x86, the mapping sequence, the command-line and `GetModuleHandleExW` problems, TLS and threads, failure modes and alternatives. |
| [`docs/images/`](docs/images/) | Banner and diagram used by this README. |
| [`poc/`](poc/) | Minimal loaders: `poc64.c` (64-bit) and `poc32.c` (32-bit), both C23 `#embed`, plus `build.sh` and `README.md`; built `poc64.exe`, `poc32.exe` and `rundir/` are gitignored. Raw embed; no compression, encoding or API hooks. |

## Scope and responsible use

TorMapped is a research proof of concept: it shows that Tor can run from memory on Windows and explains how. It is not a proxy, a VPN or a hardened loader, and it does not try to hide the embedded Tor binary — see [Limits](#limits) for what it does and does not do. Use it for research, testing and teaching, and follow the Tor Project's licence and trademark terms (see [`NOTICE.md`](NOTICE.md)).

## Limits

- "In memory" refers to the executable image. Tor still uses its data directory (`%APPDATA%\tor`; in the recorded run `torrc` was absent, so defaults were used) and writes its state there.
- The PoC binaries `poc64.exe` and `poc32.exe` contain the raw Tor binary because that is what `#embed` does; it can be carved from the host binary.
- `poc/poc64.c` implements the minimum that makes Tor start, and `poc/poc32.c` does the same for the 32-bit image. PE TLS for threads created later, and unload cleanup, are not implemented; the failure-mode table in [`docs/HOW-IT-WORKS.md`](docs/HOW-IT-WORKS.md) lists what each omitted step affects.
- The recorded runs come from one Windows 11 x64 machine; ports and PIDs vary between runs. The x86 layout figures in [`docs/HOW-IT-WORKS.md`](docs/HOW-IT-WORKS.md) are computed from its PE headers; the 32-bit loader's recorded run was under WOW64 on that machine, and it runs as a 32-bit process under WOW64 on 64-bit Windows; native 32-bit Windows is untested.

## Licence

The code and documentation in this repository are MIT-licensed; see [`LICENSE`](LICENSE). `tor.exe` is not part of this repository: `poc/build.sh` downloads the official Tor Expert Bundles from the Tor Project archive at build time, and `tor.exe` is distributed by the Tor Project under the 3-clause BSD licence. See [`NOTICE.md`](NOTICE.md) for third-party attribution and the trademark notice.

Tor is a trademark of The Tor Project; this project is not affiliated with, endorsed by or sponsored by the Tor Project.

## Contributing

Bug reports and pull requests are welcome; see [`CONTRIBUTING.md`](CONTRIBUTING.md). Participation is governed by [`CODE_OF_CONDUCT.md`](CODE_OF_CONDUCT.md). Release notes are in [`CHANGELOG.md`](CHANGELOG.md).
