A 1.44 MB boot floppy that finds the network card in an old PC, connects it to your network, and gives you FTP and remote control by Claude.

**Status:** tested in emulators only, not yet on real hardware.

### Using the image

1. Download `boot-into-puppet.img`.
2. For remote control, clone this repository and put your own key into the image. Skip this if you only need the network and FTP.

   ```
   python3 remote/puppet.py klucz boot-into-puppet.img
   ```
3. Write the image to a floppy, or copy it to the USB stick of a Gotek drive. The README has the commands.

The image contains no key, so remote control stays off until you add one. The PC needs a 386 or newer.

### Third-party software

The image includes FreeDOS, mTCP, the Crynwr packet drivers and several manufacturers' drivers, each under its own licence. `vendor/README.md` lists them, and `tools/fetch.sh` has the address of every original archive. Source code: [FreeDOS](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/), [mTCP](https://www.brutman.com/mTCP/), [Crynwr drivers](http://crynwr.com/drivers/).
