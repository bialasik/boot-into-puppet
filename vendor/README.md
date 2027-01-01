# Prebuilt components of the floppy

Binary files by other authors, unchanged. Two bugs in the Crynwr drivers are repaired in memory after loading, see `src/pkt/drvfix.asm`. `tools/fetch.sh` recreates them from the original archives and checks their SHA-256 sums (the addresses and sums are in the script).

| Directory | What it is | Source | Licence |
|---|---|---|---|
| `dos/x86BOOT.img` | FreeDOS 1.4 boot floppy: kernel, FreeCOM and tools | ibiblio, FreeDOS 1.4 Floppy Edition | GPL |
| `dos/HimemX.exe` | XMS memory | FreeDOS package `himemx` | GPL, Artistic, partly public domain |
| `dos/RDISK.COM` | RAM disk | FreeDOS package `rdisk` | free, with sources |
| `drivers/` | packet drivers from Crynwr and card manufacturers | FreeDOS package `crynwr` | Crynwr: GPL; manufacturers' drivers (including Realtek, AMD, DEC, National, Davicom): their own terms |
| `drivers/3C509116.COM` | 3C509 version 11.6 | crynwr.com | GPL |
| `drivers/E1000PKT.COM` | Intel PRO/1000 | FreeDOS package `e1000pkt` | GPL 2 |
| `mtcp/` | mTCP 2026-12-23: DHCP, FTP, HTGET, PING | brutman.com | GPL 3 |

Licence files and descriptions from the archives are in `doc/`. Only some of these files go on the floppy; the list is in `tools/mkimage.py`.

**Before making the repository public**, check the manufacturers' drivers: not all of them clearly allow redistribution. The GPL programs also require you to say where the sources are.
