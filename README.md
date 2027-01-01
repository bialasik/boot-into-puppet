# boot-into-puppet

[![Build](../../actions/workflows/build.yml/badge.svg)](../../actions/workflows/build.yml)

A single 1.44 MB boot floppy that brings an old PC onto your network and lets Claude operate it.

It boots FreeDOS, finds the network card on its own, loads the right driver and gets an IP address. From there you can transfer files over FTP, or let Claude read the screen, type, run commands and copy files through an MCP server running on your modern computer.

> **Status:** everything works in emulators (QEMU and 86Box). Nothing has been tested on real hardware yet. Reports from real machines are very welcome.

## What it does

- **Detects the card itself** on PCI, EISA, ISA Plug and Play and plain ISA, including I/O address and IRQ.
- **Supports cards from roughly 1993 to 2001** from 3Com, Intel, Realtek, AMD, DEC, SMC/WD, National and NE2000 clones, and many older ones from HP, Racal-Interlan, AT&T, Allied Telesis and others. The full list is in [CARDS.md](CARDS.md). Four drivers were written for this project because no suitable one was available or the existing ones failed in testing.
- **Gets an address by DHCP**, and falls back to a fixed one (169.254.1.200) when there is no DHCP server, for example with a cable plugged straight into a laptop.
- **Lets Claude control the machine** while FTP and other network programs keep working.

The PC needs a 386 or newer. About 4 MB of RAM is recommended; with 2 MB it works without the RAM disk.

## Quick start

### Ready-made image

1. Download `boot-into-puppet.img` from the [latest release](../../releases/latest).
2. Write it to a floppy as described below.
3. For remote control, clone this repository on your modern computer. It contains the MCP server and the command-line client.

### Build it yourself

You need `nasm`, `mtools` and Python 3. On macOS: `brew install nasm mtools`.

```
make
```

This creates `build/puppet.img`.

### Write the floppy

On macOS, with the name of your image file:

```
diskutil list                        # find the floppy drive, about 1.5 MB
diskutil unmountDisk /dev/diskN
sudo dd if=build/puppet.img of=/dev/rdiskN bs=18k
```

`dd` erases the whole disk you name, so check the number twice. With a Gotek drive, copy the image file to the USB stick instead.

Boot the PC from the floppy. It then:

1. looks for cards, first on PCI, then EISA and ISA Plug and Play, and finally plain ISA;
2. loads the driver and asks for an address by DHCP. If the card gets none, it tries the next one;
3. if no card gets an address, gives the first working one the fixed address from `ADDRESS.BAT`;
4. turns on remote control and shows the address: `Remote control is on: 192.168.1.50, UDP port 19930.`

If your card is not found, the floppy has more drivers that you can name yourself, for example `NETUP CTRONDNI 0x60 5 0x300`. The list is in `A:\NET\MANUAL.TXT`.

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
python3 remote/puppet.py find                       # find PCs on the local network
python3 remote/puppet.py screen                     # show the screen
python3 remote/puppet.py run "dir c:\"
python3 remote/puppet.py --host 192.168.1.50 info
```

A PC on the same network is found automatically. Otherwise set `PUPPET_HOST` or give Claude the address.

### Security and limits

- **There is no password.** Anyone on your internal network who knows or finds the PC's address can control it, including erasing its disks. Traffic is not encrypted either. Use it only on a network you trust, and run `PUPPET /u` on the PC to turn remote control off.
- **Only private addresses are accepted** (10.x, 172.16–31.x, 192.168.x and 169.254.x). Commands from any other address are ignored. Still, do not forward UDP port 19930 from the internet.
- **Claude gets full control of a real machine**, including its disks. Review what it wants to run.
- A program that hangs with interrupts disabled needs the reset button.
- Windows and protected-mode games are untested. Screenshots of SVGA modes are not supported.
- The DHCP lease is not renewed. If the PC stays on longer than the lease lasts, run `NETUP` again.

## Commands on the floppy

| Command | Action |
|---|---|
| `FTP server` | transfer files |
| `HTGET -o file http://...` | download over HTTP |
| `PING address` | test the connection |
| `NETUP` | detect the card and run DHCP again |
| `STATIC address mask [gateway] [dns]` | set a fixed address |
| `PUPPET`, `PUPPET /u` | turn remote control on or off |
| `NETDET 1 file.bat` | just detect the card, without loading a driver |

Save files to `R:` (a RAM disk of 8 or 2 MB, lost on restart) or to a FAT partition on `C:`. With less than about 4 MB of memory there is no RAM disk and working files go to `A:`.

The fallback address is set in `ADDRESS.BAT`. You can change it on the floppy, or in `disk/` before building. The default suits a cable plugged straight into a laptop. On a network with a router but no DHCP, enter a free address from that network.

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
| SMC/WD 8003, 8013, Ultra | ISA | Crynwr, vendor |
| 3Com 3C501, 3C505, 3C507; HP PC LAN; Racal-Interlan NI5010, NI5210, NI6510; AT&T StarLAN; Allied Telesis AT1700; DEC DE200 series; ICL EtherTeam16 | ISA | Crynwr, vendor |
| Mylex LNE390, Racal-Interlan ES3210 | EISA | Crynwr, vendor |

These cards were tested in 97 configurations. In each one the floppy downloaded a file without errors and passed the remote control test. 31 of them (the Intel PRO/10 and most of the older ISA and EISA cards) ran only on emulator models written for this project, which is weaker evidence. More models are recognised but could not be tested. VIA Rhine and SMC EPIC are recognised but have no driver yet. Details, known gaps and the to-do list are in [CARDS.md](CARDS.md).

Cards that only work through DMA, such as RTL8139, PRO/100 and PRO/1000, need a motherboard and slot with bus mastering. The floppy turns it on if the BIOS did not.

## How it works

`PUPPET.COM` is a small resident program that sits between the packet driver and everything else. It keeps packets addressed to its own UDP port and passes the rest on, so mTCP programs run unchanged. Screen, keyboard and reboot requests are handled straight from the network interrupt, which is why they still work when a program is stuck. DOS calls wait until DOS can safely take them.

| Path | Contents |
|---|---|
| `src/pkt` | own packet drivers and the card detector (x86 assembly) |
| `src/remote` | the resident agent |
| `remote` | MCP server, command-line client and [protocol description](remote/PROTOCOL.md) |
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

Files in `vendor` belong to their authors and keep their own licences; see [vendor/README.md](vendor/README.md). Most are GPL, but some manufacturers' drivers have no clear redistribution terms. The 3Com card model in `tests/qemu` comes from 86Box and is GPL-2.0-or-later. No licence has been chosen yet for the original code in this repository.

Built on [FreeDOS](https://www.freedos.org/), [mTCP](https://www.brutman.com/mTCP/) by Michael Brutman and the Crynwr packet driver collection.
