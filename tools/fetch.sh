#!/bin/bash
# Recreates vendor/ (FreeDOS, mTCP, prebuilt drivers) from the original archives and checks their SHA-256 sums.
# Not needed for a normal build: the files are in the repository.
set -euo pipefail
C="${1:-$(cd "$(dirname "$0")/.." && pwd)/vendor}"   # another directory: fetch.sh PATH
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
FD=https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files
mkdir -p "$C/dos" "$C/drivers" "$C/mtcp"
get() { # name url sha256
    curl -fsSL --retry 2 -m 300 -o "$T/$1.zip" "$2"
    echo "$3  $T/$1.zip" | shasum -a 256 -c - >/dev/null || { echo "Wrong checksum: $2" >&2; return 1; }
    mkdir "$T/$1"; unzip -qo "$T/$1.zip" -d "$T/$1"; echo "ok  $1"
}
get fdfloppy  $FD/distributions/1.4/FD14-FloppyEdition.zip 45b1fa7c52dd996c3bfa5e352ffcd410781b952a6ad629f15a4c9ec4bbaefc5a & P="$!"
get himemx    $FD/repositories/1.4/base/himemx.zip 99b44e5bbb878105486e172675a460f645cdfb5a86cc1cf1e0e549fa31f29ce6 & P="$P $!"
get rdisk     $FD/repositories/1.4/drivers/rdisk.zip 60620db54146b159bce75e9563d49612d7ffac87f01d94e22e4752105a9dd3eb & P="$P $!"
get crynwr    $FD/repositories/1.4/net/crynwr.zip b5761639a1bf4ad4fa93bfa4643ca62ae46d08412c78d45ae1b5e10d91d0b9c8 & P="$P $!"
get e1000pkt  $FD/repositories/1.4/net/e1000pkt.zip bf8eb1972bea3579010a919a7cf80343ef6c99cc468601d7238ed2cf1b1835b4 & P="$P $!"
get 3c509     http://crynwr.com/drivers/3c509116.zip 588c899a2350bc1ada223ecf9a8cb4bf139c8138286918c049bf84879b730218 & P="$P $!"
get mtcp      https://www.brutman.com/mTCP/download/mTCP_2026-12-23_upx.zip c06700cfe88f01859090061febb5f881b3270193b760e0ef0ac453c4d1dee471 & P="$P $!"
for p in $P; do wait "$p"; done
cp "$T/fdfloppy/144m/x86BOOT.img" "$T/himemx/BIN/HimemX.exe" "$T/rdisk/BIN/RDISK.COM" "$C/dos/"
cp "$T"/crynwr/DRIVERS/CRYNWR/*.COM "$T/e1000pkt/DRIVERS/E1000PKT/E1000PKT.COM" "$C/drivers/"
cp "$T/3c509/3C509.COM" "$C/drivers/3C509116.COM"   # v11.6: the version from the FreeDOS package does not work with the 3C509B
cp "$T"/mtcp/*.exe "$C/mtcp/"
echo "The components are in $C"
