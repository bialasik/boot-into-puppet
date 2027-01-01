# Network card support

As of 2027-01-01. All results come from emulators (QEMU 11.2, 86Box 7.0-beta), **not from real cards**.

Test: boot the finished image `build/puppet.img` without any hints, detect the card, load the driver, run DHCP, download 150 KB over HTTP and compare it byte by byte, then remote control: a file in both directions, the screen and a key press.

## Working (detected automatically)

| Card | Bus | Driver | Notes |
|---|---|---|---|
| 3Com 3C905, 3C905B, 3C900B | PCI | **C90XPKT** (own) | also when the BIOS left bus mastering off |
| 3Com 3C590, 3C595 | PCI | **C59XPKT** (own) | no DMA, so it works without bus mastering; picks the connector itself (TX, TP, BNC, AUI) |
| 3Com 3C592, 3C597 | EISA | **C59XPKT** (own) | |
| Intel PRO/100: 82557, 82558, 82559, 82559ER, ICH | PCI | **E100P** (own) | the prebuilt E100BPKT and E100PKT receive no packets in emulators |
| Intel PRO/1000: 82540, 82543, 82544, 82545 (copper) | PCI | **E1000P** (own) | works through I/O ports or memory above 1 MB; waits up to 6 s for the link |
| 3Com 3C515 | ISA PnP and plain ISA | **C59XPKT** (own) | no DMA |
| Intel EtherExpress PRO/10 (82595) | ISA PnP and plain ISA | EPROPKT | the detector reads the IRQ from the card's EEPROM |
| Realtek RTL8139 | PCI | RTSPKT | |
| Realtek RTL8029 and other PCI NE2000 cards | PCI | NE2000 | |
| AMD PCnet-PCI II, PCnet-FAST III | PCI | PCNTPK | |
| DEC Tulip 21040, 21140, 21143 | PCI | DC | |
| National DP83815 | PCI | C83815 | drops bursts of small frames, needs MTU 1500 |
| Realtek RTL8019AS, D-Link DE-220P | ISA PnP | NE2000 | the detector activates the card when the BIOS does not know PnP |
| AMD PCnet-ISA+ | ISA PnP | PCNTPK | |
| 3Com 3C509B | ISA | 3C509 v11.6 | the older version from the FreeDOS package does not work |
| 3Com 3C503 | ISA | 3C503 | the detector sets the IRQ; it is fixed in 86Box, tested with `[irq=5]` |
| NE2000, NE1000 and clones | ISA | NE2000, NE1000 | I/O and IRQ are measured; IRQ 3, 5, 9 and 10 checked |
| SMC/WD 8003E, 8003EB, 8013EBT | ISA | SMC_WD | the detector chooses I/O, IRQ and memory address |
| AMD PCnet-ISA, Novell NE2100 | ISA | PCNTPK, then NE2100 | IRQ and DMA are measured |

### Older and rarer cards

Also detected automatically, with the drivers from the Crynwr collection. Apart from the two marked 86Box, they were tested **only on models we wrote ourselves**, mostly from the same drivers and from Linux. That shows that detection and the driver fit together, but it is weaker evidence about a real card.

| Card | Bus | Driver | Tested on |
|---|---|---|---|
| 3Com 3C501 | ISA | 3C501 | 86Box |
| DEC DEPCA, DE100, DE200, DE201, DE202 | ISA | DEPCA | 86Box (DE202) |
| 3Com 3C505 | ISA | 3C505 + DRVFIX | own model |
| 3Com 3C507 | ISA | 3C507 | own model |
| HP PC LAN (27247A, 27250) | ISA | HPPCLAN | own model |
| HP PC LAN Adapter Plus (27247B, 27252A) | ISA | HPPCLANP | own model |
| ICL EtherTeam16 | ISA | ETHIIE | own model |
| SMC Ultra, EtherEZ | ISA | PKT8000 | own model (Ultra) |
| Racal-Interlan NI5010 | ISA | NI5010 + DRVFIX | own model |
| Racal-Interlan NI5210, NI6510 | ISA | NI5210, NI6510 | own model |
| AT&T StarLAN, EN100 | ISA | ATT | own model |
| Allied Telesis AT1700 and Fujitsu MB86965 boards | ISA | AT1700, DK86965 | own model |
| Mylex LNE390 | EISA | MYLEX | own model |
| Racal-Interlan ES3210 | EISA | ES3210 | own model |

`DRVFIX` runs after every driver is loaded and repairs two bugs of the original Crynwr drivers in memory; the files in `vendor/` stay unchanged. One damaged the data of the program that was sending (seen with the NI5010, the same code is in the 3C503, 3C523 and DEPCA drivers), the other made the 3C505 stop for good when a frame arrived during sending. Details are in `src/pkt/drvfix.asm`.

## Detected but untested

The emulators do not have these cards. Their driver is on the floppy:

- C59XPKT: 3C595-T4, 3C595-MII, the 100FX connector
- 3C509: 3C579 (EISA)
- C90XPKT: 3C900, 3C905C, 3C920, 3C980, 3CSOHO100-TX
- DM9PCIPD: Davicom DM9102
- EXP16: Intel EtherExpress 16 (ISA)
- E1000P: 82541, 82546, 82547, 82545GM and 82546GB chips
- FEAPKT: Myson MTD800 (PCI)
- EEP10PKT: Intel EtherExpress PRO/10 (PCI)
- LAN595: other boards with the Intel 82595 chip (ISA)
- AT1500: Allied Telesis AT1500 (ISA)
- PKT8232, PKT9232: SMC Elite32C Ultra and EtherPower 9232 (EISA)
- ZNOTE: Zenith Z-Note (built in)
- Micro Channel (IBM PS/2): NE/2, 3Com 3C523, Racal-Interlan NI9210, Ungermann-Bass NIC/ps2, HP 27246, Tiara LANCard, SMC/WD. Nothing on this bus has been tried, not even in an emulator.
- E1000PKT (Intel): fibre PRO/1000 82544 and 82545; also the fallback when E1000P fails

## Loaded by hand

Another 24 drivers are on the floppy for cards that cannot be recognised safely, such as the Cabletron DNI, D-Link DE-600, Kodiak, BICC Isolan and WaveLAN/AT. Type `NETUP driver 0x60 settings`; the list is in `A:\NET\MANUAL.TXT` ([source](disk/NET/MANUAL.TXT)). None of them has been tested with its card.

Not on the floppy, though present in `vendor/drivers`: Token Ring, ARCnet, LocalTalk, serial and parallel links, diagnostic tools, and drivers replaced by better ones.

## Recognised without a driver (to do)

1. VIA Rhine: VT86C100A, VT6102, VT6105 (D-Link DFE-530TX)
2. SMC EtherPower II 9432 (EPIC/100)
3. SiS 900
4. Fibre Intel PRO/1000 82542, 82543 and 82546
5. TI ThunderLAN, Tulip clones (Lite-On PNIC, Macronix, ADMtek), Sundance ST201, Winbond W89C840
6. Novell NE3210 (EISA), ICL EtherTeam16i (ISA)

Not recognised yet: SMC 91C9x, Crystal CS89x0, PCMCIA (a driver for the Xircom CreditCard Ethernet can be started by hand).

## Known gaps in our own drivers

- A link change after booting (such as moving the cable) needs the driver to be loaded again.
- E100P: no workaround for the bug in early 82557 chips, which may stop receiving at 10 Mb/s.
- C59XPKT: the connector is chosen once, while loading. After moving the cable to another connector type `NETUP`.
- C90XPKT and E100P: no mode without DMA. For the 3C90x this has to be checked in the documentation; the Intel PRO/100 does not have one.
- E1000P: the PRO/1000 works only through DMA, so it needs bus mastering. A card without I/O ports (82543) needs real mode, that is, no EMM386.
- E1000P: the 82541 and 82547 have no separate PHY setup procedure, so they may not get a link.
- PRO/10 on IRQ 2 needs a BIOS that forwards interrupt 9 as 2. An ordinary AT BIOS does, the one in QEMU does not. When the EEPROM has no IRQ set, the card is shown as having no driver.
- SMC/WD 8013EBT: when the card memory is fixed at an address other than D000h, the driver does not load (in 86Box with `ram_addr=D8000`).
- Cards with their own memory must not overlap the video BIOS. Some video BIOSes reach beyond C8000h (the one in QEMU up to C9A00h); a card set to C8000h then crashes the computer sooner or later. Move the card to D0000h or so.
- 3C515 at address 3E0h conflicts with the floppy controller. It has to be moved with the 3Com setup program.

## Running the tests

```
make
python3 tests/disk.py qemu:rtl8139 box:3c905b 'box:ne2k[irq=5,base=0320]'   # finished floppy on chosen cards
python3 tests/edge.py                                                       # no card, two cards, little RAM, FTP, fixed address, driver named by hand
python3 tests/remote.py                                                     # remote control, also with lost packets and during FTP
python3 tests/nic.py name box:3c905b 'C90XPKT 0x60' build/C90XPKT.COM       # just the driver
python3 tests/dbg.py box:ne2k 'NETDET 1 X.BAT;call X.BAT;DHCP'              # your own commands and a screen capture
```

Some cards are in no emulator. `tests/qemu/build.sh` builds a separate QEMU in `.cache` that adds them:

- 3C590, 3C595, 3C592, 3C597, 3C515: the 3Com chip model from 86Box. The `media=` option (e.g. `qemu:3c590,media=bnc`) says which connector the cable is in. The model aborts the test when the driver uses DMA.
- `epro10`, `epro10p`: **our own** model of the Intel 82595, written from the Linux and Crynwr drivers. EPROPKT also comes from Crynwr, so this test says less than the others about a real card.
- `hppclan`, `hpplus`, `ethiie`, `smcultra`, `ni5010`, `ni5210`, `ni6510`, `attlan`, `3c505`, `3c507`, `at1700`, `dk86965` (use `isapc:`), `lne390`, `es3210` (EISA, use `qemu:`): **our own** models in `tests/qemu/oldisa.c`, written from the Crynwr and Linux drivers. Options: `iobase`, `irq`, `mem`, `slot`.
- `e1000-82543gc` and working I/O ports in the `+e1000...` cards: our patch to the QEMU model.

The tests choose this QEMU by the card name. A `+` before the name forces it for the others.

86Box needs a dump of the DE202 boot ROM for `box:de202`. An empty file is enough for these tests; `PUPPET_ROMS` names the ROM directory to use. The test machine uses D0000h itself, so give the card another address: `box:de202[mem_base=e0000,irq=11]`.

Variables: `V=1` (full output), `LIMIT` (seconds), `WORKERS`, `REALTIME=1` (86Box at normal speed), and for `nic.py` also `MTU` and `ROUNDS`.
