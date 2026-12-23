# Notices

TorMapped is an independent project. The source code and documentation in this repository are licensed under the MIT Licence; see [`LICENSE`](LICENSE).

## Trademarks

Tor is a trademark of The Tor Project; all rights reserved. TorMapped is not affiliated with, endorsed by or sponsored by The Tor Project. The name Tor is used descriptively to identify the Tor Project's software, and the Tor onion logo is not used. For official Tor software and information, see <https://www.torproject.org/>.

## Tor software and the Tor Expert Bundle

This repository does not redistribute `tor.exe` or any other file from the Tor Expert Bundle. By default, `poc/build.sh` downloads the latest stable `tor-expert-bundle-windows-x86_64-<version>.tar.gz` and `tor-expert-bundle-windows-i686-<version>.tar.gz` from `dist.torproject.org` at build time (or the version set in `TOR_VERSION`), verifies each SHA-256 against the version's `sha256sums-signed-build.txt`, and embeds only `tor/tor.exe` into the built `poc64.exe` and `poc32.exe`. The recorded runs used the 16.0.4 bundles, which contain Tor 0.4.9.18.

`tor.exe` is distributed by the Tor Project under the 3-clause BSD licence. The licence text and third-party notices shipped in the Expert Bundles are in their `docs/tor.txt`; the current Tor source licence is at <https://gitlab.torproject.org/tpo/core/tor/-/blob/main/LICENSE>.

The Expert Bundles also contain components that this repository does not use or redistribute, each under its own licence:

- `tor/tor-gencert.exe` — Tor, 3-clause BSD licence.
- `tor/pluggable_transports/lyrebird.exe` — Lyrebird (The Tor Project, Yawning Angel), 2-clause BSD licence; third-party notices in the bundle's `docs/lyrebird.txt`.
- `tor/pluggable_transports/conjure-client.exe` — Tor Conjure pluggable transport (The Tor Project), 3-clause BSD licence; third-party notices in the bundle's `docs/conjure.txt`.
- `data/geoip`, `data/geoip6` — derived from the IPFire Location Database, Creative Commons Attribution-ShareAlike 4.0 International (CC BY-SA 4.0); see each bundle's `docs/tor.txt`.
- `data/torrc-defaults` and `tor/pluggable_transports/pt_config.json` are configuration files, and `tor/pluggable_transports/README.CONJURE.md` is documentation, shipped as part of the bundle.

In the 16.0.4 bundles `tor.exe` statically links OpenSSL 3.5.10 (Apache License 2.0), Libevent 2.1.13-stable (3-clause BSD licence) and zlib 1.4 (zlib licence); other versions carry their own. Their notices are in the bundles' `docs/openssl.txt`, `docs/libevent.txt` and `docs/zlib.txt`, and further third-party notices are in `docs/tor.txt`.

## Built binaries

A built `poc64.exe` or `poc32.exe` embeds `tor.exe` verbatim. Redistributing such a binary therefore redistributes Tor in binary form, and the 3-clause BSD licence requires reproducing Tor's copyright notice, list of conditions and disclaimer (the bundles' `docs/tor.txt`). The built `poc64.exe`, `poc32.exe` and downloaded `tor.exe` are not committed to this repository (see `.gitignore`).
