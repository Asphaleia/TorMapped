# TorMapped PoC

Proof that a Windows executable can carry `tor.exe` **raw and unencrypted inside
its own binary** (C23 `#embed`, zero transformation of any byte) and run Tor from
memory in its own process — no `tor.exe` on disk, no `tor.exe` child process, no
`tor.exe` loaded module, no compression, encryption, reflective DLL, shellcode,
MinHook or API hooks.

Two loaders are provided: `poc64.c` embeds the 64-bit Tor (`poc64.exe`, PE32+,
x64) and `poc32.c` embeds the 32-bit Tor (`poc32.exe`, PE32, x86). Both are
single console programs that validate the embedded PE headers, map the image at
a fresh `VirtualAlloc` base, apply base relocations, resolve imports, point
UCRT's command-line globals at Tor's arguments, apply per-section protections,
set up TLS and run the TLS callbacks, then call tor.exe's normal PE entry point.
The x64 loader also registers the `.pdata` exception directory. Tor's CRT
startup and `main()` do the rest: Tor reads its config, opens a SOCKS listener
on `127.0.0.1:19055`, bootstraps, and runs inside `poc64.exe`/`poc32.exe`.

## Files

| File | What |
|---|---|
| `poc64.c` | x64 loader + C23 `#embed "tor64.exe"` |
| `poc32.c` | x86 loader + C23 `#embed "tor32.exe"` |
| `build.sh` | downloads the official Tor Expert Bundle(s) (or uses a local `tor.exe`), verifies the hashes, compiles, removes the temporary copies |
| `poc64.exe`, `poc32.exe` | built loaders (gitignored) |
| `rundir/poc64.exe`, `rundir/poc32.exe` | copies used for the verification run, one at a time; the directory holds only the copy being run (gitignored) |
| `README.md` | this file |

## Build

Requirements:

* Windows 11 and a POSIX shell (git-bash or MSYS2).
* C compilers with C23 `#embed`: MSYS2 mingw-w64 **gcc >= 15** (tested with gcc
  16.2): `gcc` on `PATH` for x64 (`mingw-w64-x86_64-gcc`) and
  `i686-w64-mingw32-gcc` on `PATH` for x86 (`mingw-w64-i686-gcc`). `build.sh`
  hard-codes no toolchain path. If a compiler is missing it prints the matching
  `pacman -S` hint.
* `curl` or `wget`, `tar` and `sha256sum` for the default download, plus the
  POSIX text utilities `build.sh` uses (`awk`, `grep`, `head`, `od`, `sort`,
  `tail`, `tr`).
* No copy of `tor.exe` is needed: `build.sh` downloads the official Tor Expert
  Bundle from the Tor Project archive and verifies it. For 16.0.4:

  | Item | x64 | x86 |
  |---|---|---|
  | bundle | `tor-expert-bundle-windows-x86_64-16.0.4.tar.gz` | `tor-expert-bundle-windows-i686-16.0.4.tar.gz` |
  | bundle SHA-256 | `a604c095282582fb7a466a47c945715f0ea148cbe8bbfe71a070970c702dbbd9` | `321a3a27026edbf40d0576515ea0c133b9848e36dd0e4c0e3c318d1704ce9db9` |
  | member | `tor/tor.exe`, 10,258,944 bytes | `tor/tor.exe`, 8,930,816 bytes |
  | `tor.exe` SHA-256 | `67a4e82af0ff88e04d0cda06d185ce9f140001f182d485295f6e0442925abf43` (Tor 0.4.9.18) | `3db2759e4776c6709a627bc7c98b164116b9b4603c6038445e2e066ca4a6b63e` (Tor 0.4.9.18) |

```sh
cd poc
./build.sh                          # builds poc64.exe and poc32.exe
./build.sh x64                      # only poc64.exe
./build.sh x86                      # only poc32.exe
./build.sh x86 path/to/tor.exe      # or use a local tor.exe for that arch
TOR_VERSION=16.0.4 ./build.sh       # pin the Tor Expert Bundle version
```

With no local path, `build.sh` resolves the newest stable version directory in
`https://dist.torproject.org/torbrowser/` unless `TOR_VERSION` is set, downloads
`tor-expert-bundle-windows-x86_64-<ver>.tar.gz` for x64 and
`tor-expert-bundle-windows-i686-<ver>.tar.gz` for x86, checks each against that
version's `sha256sums-signed-build.txt`, and unpacks `tor/tor.exe` into `.tmp/`.
A local file passed as the second argument (or alone, in which case its PE
machine type selects x64 or x86) is copied beside the source as `tor64.exe` or
`tor32.exe` for `#embed`. In every case the copies and `.tmp/` are removed again,
whether gcc succeeds or fails. It runs:

```sh
gcc -std=c23 -O2 -static -Wall -Wextra -Wl,--no-insert-timestamp -o poc64.exe poc64.c
i686-w64-mingw32-gcc -std=c23 -O2 -static -Wall -Wextra -Wl,--no-insert-timestamp -o poc32.exe poc32.c
```

`-static` links each loader against `msvcrt.dll` only, so `ucrtbase.dll` is
loaded fresh by Tor's imports and has not parsed the host command line. gcc on
Windows needs a native temp path; an MSYS-style `/tmp` `TMPDIR` makes it fail
silently, so `build.sh` redirects any `TMPDIR` starting with `/` to a local
`.tmp/` directory (gitignored). `-Wl,--no-insert-timestamp` makes the output
reproducible: the same source, `tor.exe` and gcc give the same SHA-256 every
time. The MSYS2 toolchain directories need to be on `PATH`; with the default MSYS2
install root that is `PATH="/c/msys64/mingw64/bin:/c/msys64/mingw32/bin:$PATH"`.

## Run

```sh
cd poc
mkdir -p rundir && cp -f poc32.exe rundir/poc32.exe   # or poc64.exe
cd rundir
./poc32.exe
```

`rundir/` contains only the loader. Wait for `Bootstrapped 100% (done): Done`
(about 3 seconds). The x64 loader prints:

```text
[poc] mapped at 0x..., relocation delta +... (0x...)
[poc] IAT shim: KERNEL32.dll!GetModuleHandleExW
[poc] UCRT _acmdln/_wcmdln -> "tor.exe --SocksPort 19055 --Log "notice stdout""
[poc] TLS callback 0x...
[poc] TLS callback 0x...
[poc] entry point 0x...
```

The x86 loader prints the same lines (no unwind-table line in either; x86 has no
exception directory). Both are followed by Tor's own log: version, torrc notice,
GeoIPFile warnings, `Opening Socks listener on 127.0.0.1:19055`, `Opened Socks
listener connection (ready)`, and `Bootstrapped 100% (done): Done`. Stop it with
`taskkill /F /IM poc64.exe` or `taskkill /F /IM poc32.exe` (or `/PID <pid>`).

Tor uses its normal DataDirectory `%APPDATA%\tor` (defaults when `torrc` is
absent); that is Tor's own behaviour, not something the loader writes.

## Check by hand

From another shell while the loader is running (substitute `poc32.exe` or
`poc64.exe`):

```sh
tasklist | grep -iE '^poc(32|64)\.exe|^tor\.exe'  # only the poc; no tor.exe
netstat -ano | grep ':19055' | grep LISTENING     # LISTENING, PID = poc PID
powershell.exe -NoProfile -Command "(Get-Process -Id <pid>).Modules.ModuleName"
ls tor.exe 2>/dev/null || echo "no tor.exe on disk"
curl --socks5-hostname 127.0.0.1:19055 https://check.torproject.org/api/ip
# {"IsTor":true,"IP":"..."}
```

For `poc32.exe`, run the PowerShell line from the 32-bit PowerShell
(`%SystemRoot%\SysWOW64\WindowsPowerShell\v1.0\powershell.exe`); the 64-bit one
lists only the WOW64 layer, while the module list holds the host's modules and
no `tor.exe`. `tasklist` and `netstat -ano` show only the loader, with the
listener owned by its PID. From the repository root, `find . -iname tor.exe`
prints nothing while the PoC runs. A SOCKS5 request through `127.0.0.1:19055`
exits through Tor, so `check.torproject.org` reports `IsTor:true`.

## What the loader does

1. Validates the embedded image's DOS/NT headers (`IMAGE_NT_HEADERS64` +
   `AMD64` in `poc64.c`, `IMAGE_NT_HEADERS32` + `I386` in `poc32.c`), then
   copies headers and sections into a `VirtualAlloc` allocation.
2. Updates the mapped `ImageBase` and applies every base relocation: `DIR64` on
   x64, `HIGHLOW` (32-bit add of the delta) on x86.
3. Resolves all imports by name or ordinal; the `KERNEL32!GetModuleHandleExW`
   slot is replaced by the local IAT shim.
4. Points `ucrtbase`'s `_acmdln`/`_wcmdln` at
   `tor.exe --SocksPort 19055 --Log "notice stdout"` via
   `__p__acmdln()`/`__p__wcmdln()`. (Each loader patches the 32-bit or 64-bit
   `ucrtbase.dll` of its own process, the same UCRT that Tor's imports resolve
   to.)
5. Applies per-section protections (`PAGE_EXECUTE_READ`, `PAGE_READONLY`,
   `PAGE_READWRITE`).
6. x64 only: registers the `.pdata` exception directory with
   `RtlAddFunctionTable`. x86 has no exception directory, so `poc32.c` skips it.
7. Sets up TLS: `TlsAlloc`, `*AddressOfIndex`, the TLS template copied into a
   zero-filled block stored in the current thread's TEB TLS array, and runs the
   two TLS callbacks with `(base, DLL_PROCESS_ATTACH, NULL)`. `poc64.c` reads the
   TEB via `gs:0x30` and the TLS array at TEB+0x58; `poc32.c` uses `fs:0x18` and
   TEB+0x2C.
8. Calls the PE entry point (`base + AddressOfEntryPoint`).

## What was needed beyond pure mapping

* **Base relocations — required.** The image is mapped at an arbitrary base
  (the delta is non-zero; x64 preferred base `0x140000000`, x86 `0x400000`). Skipping
  relocations crashes at the entry point.
* **UCRT command-line globals — required.** Tor's UCRT startup builds `argv`
  from `_acmdln`/`_wcmdln` via `_configure_narrow_argv`. The host's CRT startup
  caused kernelbase to cache the process command line and `ucrtbase` copied it when Tor's imports loaded it, so patching the PEB
  is not enough (`GetCommandLineA`/`GetCommandLineW` keep returning the host string). Writing
  through `__p__acmdln()`/`__p__wcmdln()` before the entry point fixes this
  without an API hook. With the patch disabled, Tor starts with defaults and
  listens on 9050 instead of 19055.
* **`KERNEL32!GetModuleHandleExW` IAT shim — required.** Statically linked
  OpenSSL calls `GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|...PIN,
  ...)` to pin its own module. Windows' loader does not know the
  `VirtualAlloc`'ed image, so the call fails and Tor dies with
  `BUG: subsystem crypto (at 7) initialization failed.` The loader points that
  one IAT slot at a wrapper that returns `base` for addresses in
  `[base, base+SizeOfImage)` and forwards everything else to the real API. No
  MinHook, code detour or system-DLL patching.
* **TLS setup and callbacks — included for correctness.** `tor.exe` has a TLS
  directory with 8 bytes of raw data (x64) / 4 bytes (x86) and two callbacks.
  Skipping TLS still reached 100% bootstrap in the omission test, but a correct
  loader must set it up and run the callbacks.
* **`RtlAddFunctionTable` (x64) — included for correctness.** Skipping it still
  reached 100% bootstrap in the omission test (no SEH/unwind path was
  exercised), but it registers the image's `.pdata` table so SEH/unwind works.
  x86 uses the linked SEH chain and has no such table.
* **Not used:** compression, XOR/rotation encoding, MinHook, detours, API hooks,
  reflective DLL, shellcode or payload injection. The tor image is a plain
  `#embed` of the original file: the full `tor.exe` (10,258,944 bytes x64,
  8,930,816 bytes x86) is present verbatim inside the corresponding loader.

## Notes

* "In memory" refers to the executable image. Tor still uses its normal
  DataDirectory (`%APPDATA%\tor`) and writes its state there.
* `poc64.exe`/`poc32.exe` contain raw `tor.exe` bytes at rest because that is
  what `#embed` does; the bytes can be carved out of the host binary. Compression
  and encoding are not part of this PoC.
* PE TLS for threads created later and unload cleanup are not implemented; the
  PoC keeps the image mapped for the process lifetime.
* See `../docs/HOW-IT-WORKS.md` for the long-form explanation.
