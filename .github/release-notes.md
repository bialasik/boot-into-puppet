A 1.44 MB boot floppy that finds the network card in an old PC, connects it to your network, and gives you FTP and remote control by Claude.

**Status:** tested in emulators only, not yet on real hardware.

### New in 0.2.0

- 70 drivers instead of 18. 46 are chosen automatically, now also for many older ISA and EISA cards; 24 more can be named by hand (`NETUP driver 0x60 settings`, list in `A:\NET\MANUAL.TXT`).
- Two bugs in the original Crynwr drivers are repaired when a driver is loaded.
- Remote control no longer needs a key. **The client from 0.1.0 does not work with this floppy, and the other way round:** update both.
- Everything is in English. `SIEC` is now `NETUP`, and `ADRES.BAT` is now `ADDRESS.BAT`.

`CARDS.md` says which cards were tested, and how.

### Using the image

1. Download `boot-into-puppet.img`.
2. Write the image to a floppy, or copy it to the USB stick of a Gotek drive. The README has the commands.
3. For remote control, clone this repository on your modern computer and open it in Claude Code.

The PC needs a 386 or newer.

**Remote control has no password.** Anyone on your internal network can control the PC, including its disks. Commands from public internet addresses are ignored. Run `PUPPET /u` on the PC to turn it off.

### Third-party software

The image includes FreeDOS, mTCP, the Crynwr packet drivers and several manufacturers' drivers, each under its own licence. `vendor/README.md` lists them, and `tools/fetch.sh` has the address of every original archive. Source code: [FreeDOS](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/), [mTCP](https://www.brutman.com/mTCP/), [Crynwr drivers](http://crynwr.com/drivers/).
