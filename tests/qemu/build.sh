#!/bin/bash
# Builds a separate QEMU in .cache/qemu-src with cards that no emulator has:
#   3c590, 3c595 (PCI), 3c592, 3c597 (EISA), 3c515 (ISA)   - the 3Com chip model comes from 86Box (GPL-2.0-or-later)
#   epro10, epro10p (ISA)                                  - our own model of the Intel 82595
#   hppclan, hpplus, ethiie, smcultra, ni5010, ni5210, ni6510, attlan, 3c505, 3c507, at1700, dk86965 (ISA), lne390, es3210 (EISA) - our own models
#   e1000*                                                 - patch: working I/O ports and the 82543 chip
# Needs: glib, pixman, libslirp, pkg-config.
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); D="$H/../../.cache/qemu-src"; V=11.2.0; mkdir -p "$D"; cd "$D"
if [ ! -d qemu-$V ]; then
    curl -fsSL -o qemu.tar.xz https://download.qemu.org/qemu-$V.tar.xz
    tar xJf qemu.tar.xz --exclude='qemu-*/roms/*' --exclude='qemu-*/tests/tcg*'; rm qemu.tar.xz
fi
[ -x venv/bin/ninja ] || { python3 -m venv venv; venv/bin/pip -q install ninja; }
export PATH="$D/venv/bin:$PATH"; cd qemu-$V
grep -v '#include <86box/\|#include "cpu.h"\|^#define HAVE_STDARG_H' "$H/86box_3c59x_eisa.c" > model.tmp
cmp -s model.tmp hw/net/model.inc || cp model.tmp hw/net/model.inc; rm model.tmp
cp "$H/c59x.c" "$H/epro10.c" "$H/oldisa.c" "$H/isapnp.h" hw/net/
for f in c59x epro10 oldisa; do grep -q "$f.c" hw/net/meson.build || echo "system_ss.add(files('$f.c'))" >> hw/net/meson.build; done
[ -f hw/net/e1000.c.orig ] || cp hw/net/e1000.c hw/net/e1000.c.orig
cp hw/net/e1000.c.orig hw/net/e1000.c; patch -s -p1 < "$H/e1000.patch"
mkdir -p build; cd build
[ -f build.ninja ] || ../configure --target-list=i386-softmmu --without-default-features --enable-system --enable-tcg --enable-slirp \
    --enable-hmp --disable-werror --disable-docs --disable-tools --disable-guest-agent --disable-install-blobs
ninja qemu-system-i386
