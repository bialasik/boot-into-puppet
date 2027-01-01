# boot-into-puppet

[![Build](../../actions/workflows/build.yml/badge.svg)](../../actions/workflows/build.yml)

A single 1.44 MB boot floppy that brings an old PC onto your network and lets Claude operate it.

It boots FreeDOS, finds the network card on its own, loads the right driver and gets an IP address. From there you can transfer files over FTP, or let Claude read the screen, type, run commands and copy files through an MCP server running on your modern computer.

[Polska wersja](README.pl.md)

> **Status:** everything works in emulators (QEMU and 86Box). Nothing has been tested on real hardware yet. Reports from real machines are very welcome.

## What it does

- **Detects the card itself** on PCI, EISA, ISA Plug and Play and plain ISA, including I/O address and IRQ.
- **Supports cards from roughly 1993 to 2001** from 3Com, Intel, Realtek, AMD, DEC, SMC/WD, National and NE2000 clones. Four drivers were written for this project because no suitable one was available or the existing ones failed in testing.
- **Gets an address by DHCP**, and falls back to a fixed one (169.254.1.200) when there is no DHCP server, for example with a cable plugged straight into a laptop.
- **Lets Claude control the machine** while FTP and other network programs keep working.

The PC needs a 386 or newer. About 4 MB of RAM is recommended; with 2 MB it works without the RAM disk.

## Quick start

### Ready-made image

1. Download `boot-into-puppet.img` from the [latest release](../../releases/latest).
2. For remote control, clone this repository and put your own key into the image. Skip this if you only need the network and FTP.

   ```
   python3 remote/puppet.py klucz boot-into-puppet.img
   ```

   This creates `klucz.txt` if you do not have a key yet. The released image has none, so remote control stays off until you add it.
3. Write the image to a floppy as described below.

### Build it yourself

You need `nasm`, `mtools` and Python 3. On macOS: `brew install nasm mtools`.

```
make
```

This creates `build/puppet.img` and a random key in `klucz.txt`, which is also written to the floppy.

### Write the floppy

On macOS, with the name of your image file:

```
diskutil list                        # find the floppy drive, about 1.5 MB
diskutil unmountDisk /dev/diskN
sudo dd if=build/puppet.img of=/dev/rdiskN bs=18k
```

`dd` erases the whole disk you name, so check the number twice. With a Gotek drive, copy the image file to the USB stick instead.

Boot the PC from the floppy. On-screen messages are in Polish; `Zdalne sterowanie wlaczone` followed by an address means remote control is ready.

## Remote control with Claude

Open this folder in Claude Code and approve the `puppet` MCP server when asked. Then ask in plain language, for example "what is on drive C: of the old PC?".

| Tool | Purpose |
|---|---|
| `pc_info` | address, memory, drives, what is running |
| `pc_screen` | current screen: text, or an image in CGA, EGA and VGA modes |
| `pc_run` | run a DOS command and get its output and exit code |
| `pc_keys`, `pc_wait` | type, and wait for text to appear |
| `pc_list`, `pc_read_file`, `pc_write_file` | work with files on the PC |
| `pc_upload`, `pc_download` | copy files in either direction |
| `pc_reboot` | restart and wait for the PC to come back |

The same works from a terminal:

```
python3 remote/puppet.py szukaj                     # find PCs on the local network
python3 remote/puppet.py ekran                      # show the screen
python3 remote/puppet.py run "dir c:\"
python3 remote/puppet.py --host 192.168.1.50 info
```

A PC on the same network is found automatically. Otherwise set `PUPPET_HOST` or give Claude the address.

### Security and limits

- **Commands are signed, traffic is not encrypted.** Without the key nobody can send commands, but anyone who can sniff your network can see the screen and what is typed. Use it only on a trusted local network and never expose UDP port 19930 to the internet.
- **Claude gets full control of a real machine**, including its disks. Review what it wants to run.
- A program that hangs with interrupts disabled needs the reset button.
- Windows and protected-mode games are untested. Screenshots of SVGA modes are not supported.
- The DHCP lease is not renewed. If the PC stays on longer than the lease lasts, run `SIEC` again.

## Commands on the floppy

| Command | Action |
|---|---|
| `FTP server` | transfer files |
| `HTGET -o file http://...` | download over HTTP |
| `PING address` | test the connection |
| `SIEC` | detect the card and run DHCP again |
| `STATIC address mask [gateway] [dns]` | set a fixed address |
| `PUPPET`, `PUPPET /u` | turn remote control on or off |

Save files to `R:` (a RAM disk, lost on restart) or to a FAT partition on `C:`. The fallback address is set in `ADRES.BAT`.

## Supported cards

| Cards | Bus | Driver |
|---|---|---|
| 3Com 3C905, 3C905B, 3C900B | PCI | own |
| 3Com 3C590, 3C595, 3C592, 3C597, 3C515 | PCI, EISA, ISA | own |
| Intel PRO/100 (82557, 82558, 82559, ICH) | PCI | own |
| Intel PRO/1000, copper (82540, 82543, 82544, 82545) | PCI | own |
| Intel EtherExpress PRO/10 | ISA | Crynwr |
| 3Com 3C509B, 3C503 | ISA | Crynwr |
| Realtek RTL8139, RTL8029, RTL8019AS | PCI, ISA | vendor, Crynwr |
| NE2000, NE1000 and clones | PCI, ISA | Crynwr |
| AMD PCnet, Novell NE2100 | PCI, ISA | vendor, Crynwr |
| DEC Tulip 21040, 21140, 21143 | PCI | vendor |
| National DP83815 | PCI | vendor |
| SMC/WD 8003, 8013 | ISA | Crynwr |

These cards were tested in 68 configurations. In each one the floppy downloaded a file without errors and passed the remote control test. More models are recognised but could not be tested. VIA Rhine and SMC EPIC are recognised but have no driver yet. Details, known gaps and the to-do list are in [KARTY.md](KARTY.md) (in Polish).

Cards that only work through DMA, such as RTL8139, PRO/100 and PRO/1000, need a motherboard and slot with bus mastering. The floppy turns it on if the BIOS did not.

## How it works

`PUPPET.COM` is a small resident program that sits between the packet driver and everything else. It keeps packets addressed to its own UDP port and passes the rest on, so mTCP programs run unchanged. Screen, keyboard and reboot requests are handled straight from the network interrupt, which is why they still work when a program is stuck. DOS calls wait until DOS can safely take them.

| Path | Contents |
|---|---|
| `src/pkt` | own packet drivers and the card detector (x86 assembly) |
| `src/remote` | the resident agent |
| `remote` | MCP server, command-line client and [protocol description](remote/PROTOKOL.md) (in Polish) |
| `disk` | batch files and configuration for the floppy |
| `vendor` | prebuilt FreeDOS, mTCP and third-party drivers |
| `tests` | automated tests, including extra card models for QEMU |

## Tests

The tests boot the finished floppy image in emulators:

```
tests/fetch86box.sh                            # 86Box for macOS; ROMs are not included
tests/qemu/build.sh                            # QEMU with the missing 3Com and Intel cards
python3 tests/disk.py qemu:rtl8139 box:3c905b  # chosen cards
python3 tests/edge.py                          # no card, two cards, little RAM, FTP, no DHCP
python3 tests/remote.py                        # remote control
```

GitHub Actions builds the image on every push and boots it in QEMU on a selection of cards. Pushing a tag such as `v0.1.0` publishes a release.

## Licences

Files in `vendor` belong to their authors and keep their own licences; see [vendor/README.md](vendor/README.md) (in Polish). Most are GPL, but some manufacturers' drivers have no clear redistribution terms. The 3Com card model in `tests/qemu` comes from 86Box and is GPL-2.0-or-later. No licence has been chosen yet for the original code in this repository.

Built on [FreeDOS](https://www.freedos.org/), [mTCP](https://www.brutman.com/mTCP/) by Michael Brutman and the Crynwr packet driver collection.
