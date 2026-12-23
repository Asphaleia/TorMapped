#!/bin/sh
# Build the TorMapped PoCs: poc64.exe (x64) and poc32.exe (x86).
#
# By default both are built. For each, the latest stable Tor Expert Bundle is
# resolved from https://dist.torproject.org/torbrowser/, its SHA-256 is taken
# from that version's sha256sums-signed-build.txt, tor/tor.exe is extracted and
# embedded with C23 #embed. Pin a version with TOR_VERSION, or pass a local
# tor.exe for the selected architecture.
#
# Needs: curl or wget, tar, sha256sum, and C compilers with C23 #embed
# (MSYS2 mingw-w64 gcc >= 15): gcc for x64, i686-w64-mingw32-gcc for x86.
#
#   usage: ./build.sh [all|x64|x86] [path/to/tor.exe]
#          TOR_VERSION=16.0.4 ./build.sh
set -eu

cd "$(dirname "$0")"

# gcc on Windows needs a native temp path: an MSYS-style /tmp TMPDIR makes it
# exit 1 without printing anything. Point a POSIX TMPDIR at a local .tmp dir.
case "${TMPDIR:-}" in
    /*)
        TMPDIR="$(pwd -W)/.tmp"
        mkdir -p "$TMPDIR"
        export TMPDIR
        ;;
esac

BASE_URL="https://dist.torproject.org/torbrowser"
tmp=".tmp"
mkdir -p "$tmp"
trap 'rm -rf "$tmp"; rm -f ./tor64.exe ./tor32.exe' EXIT HUP INT TERM

usage() {
    echo "usage: $0 [all|x64|x86] [path/to/tor.exe]" >&2
    echo "       TOR_VERSION=16.0.4 $0 [all|x64|x86]" >&2
    exit 2
}

fetch() {   # fetch URL FILE
    if command -v curl >/dev/null 2>&1; then
        curl -fsSL -o "$2" "$1"
    else
        wget -q -O "$2" "$1"
    fi
}

pe_machine() {   # print x64 or x86 for a PE file
    [ -f "$1" ] || return 1
    magic="$(od -An -tx1 -N2 "$1" | tr -d ' \r\n')"
    [ "$magic" = "4d5a" ] || return 1
    lfanew="$(od -An -tu4 -j60 -N4 "$1" | tr -d ' \r\n')"
    machine="$(od -An -tx2 -j$((lfanew + 4)) -N2 "$1" | tr -d ' \r\n')"
    case "$machine" in
        8664) echo x64 ;;
        014c) echo x86 ;;
        *) return 1 ;;
    esac
}

arch="all"
if [ $# -gt 0 ]; then
    case "$1" in
        all|x64|x86) arch="$1"; shift ;;
    esac
fi
if [ $# -gt 1 ]; then
    usage
fi
local_tor="${1:-}"
if [ -n "$local_tor" ] && [ ! -f "$local_tor" ]; then
    echo "error: $local_tor not found" >&2
    usage
fi
if [ -n "$local_tor" ] && [ "$arch" = all ]; then
    arch="$(pe_machine "$local_tor" || true)"
    if [ -z "$arch" ]; then
        echo "error: cannot tell whether $local_tor is x64 or x86; pass x64 or x86" >&2
        usage
    fi
fi

want_x64=0
want_x86=0
case "$arch" in
    all) want_x64=1; want_x86=1 ;;
    x64) want_x64=1 ;;
    x86) want_x86=1 ;;
esac

if [ "$want_x64" = 1 ] && ! command -v gcc >/dev/null 2>&1; then
    echo "error: gcc not found (MSYS2: pacman -S mingw-w64-x86_64-gcc)" >&2
    exit 1
fi
if [ "$want_x86" = 1 ] && ! command -v i686-w64-mingw32-gcc >/dev/null 2>&1; then
    echo "error: i686-w64-mingw32-gcc not found (MSYS2: pacman -S mingw-w64-i686-gcc)" >&2
    exit 1
fi

version="${TOR_VERSION:-}"
if [ -z "$local_tor" ] && [ -z "$version" ]; then
    fetch "$BASE_URL/" "$tmp/index.html"
    version="$(grep -oE 'href="[0-9]+\.[0-9]+(\.[0-9]+)?/"' "$tmp/index.html" |
        tr -d 'href="/' | sort -V | tail -1)"
    if [ -z "$version" ]; then
        echo "error: cannot determine the latest Tor version from $BASE_URL/" >&2
        exit 1
    fi
fi
if [ -n "$version" ] && [ -z "$local_tor" ]; then
    echo "Tor Expert Bundle $version"
    fetch "$BASE_URL/$version/sha256sums-signed-build.txt" "$tmp/sha256sums.txt"
fi

build_one() {   # x64|x86
    a="$1"
    if [ "$a" = x64 ]; then
        cc=gcc
        bundle="tor-expert-bundle-windows-x86_64-$version.tar.gz"
        src=poc64.c
        out=poc64.exe
        embed=tor64.exe
    else
        cc=i686-w64-mingw32-gcc
        bundle="tor-expert-bundle-windows-i686-$version.tar.gz"
        src=poc32.c
        out=poc32.exe
        embed=tor32.exe
    fi
    if [ -n "$local_tor" ]; then
        tor="$local_tor"
    else
        fetch "$BASE_URL/$version/$bundle" "$tmp/$bundle"
        expected="$(awk -v n="$bundle" '$2 == n { print $1 }' "$tmp/sha256sums.txt" | head -1)"
        if [ -z "$expected" ]; then
            echo "error: no SHA-256 for $bundle in sha256sums-signed-build.txt" >&2
            exit 1
        fi
        echo "$expected  $tmp/$bundle" | sha256sum -c -
        mkdir -p "$tmp/$a"
        tar -xzf "$tmp/$bundle" -C "$tmp/$a" tor/tor.exe
        tor="$tmp/$a/tor/tor.exe"
    fi
    if [ "$tor" != "./$embed" ] && [ "$tor" != "$embed" ]; then
        cp -f "$tor" "./$embed"
    fi
    "$cc" -std=c23 -O2 -static -Wall -Wextra -Wl,--no-insert-timestamp -o "$out" "$src"
    echo "built $(pwd)/$out"
}

if [ "$want_x64" = 1 ]; then
    build_one x64
fi
if [ "$want_x86" = 1 ]; then
    build_one x86
fi
