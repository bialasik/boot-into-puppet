#!/usr/bin/env python3
"""Builds the 1.44 MB floppy: build/puppet.img (or the path given as the first argument)."""
import os, shutil, subprocess, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VENDOR = ROOT + "/vendor"  # FreeDOS, mTCP and prebuilt drivers, see vendor/README.md
ENV = dict(os.environ, MTOOLS_SKIP_CHECK="1", MTOOLS_NO_VFAT="1")
BASE = VENDOR + "/dos/x86BOOT.img"
D, M, B = VENDOR + "/drivers/", VENDOR + "/mtcp/", ROOT + "/build/"
# drivers that NETDET loads by itself
AUTO = ("RTSPKT NE2000 NE1000 PCNTPK DC C83815 DM9PCIPD E1000PKT SMC_WD 3C503 NE2100 EXP16 EPROPKT TERMIN FEAPKT EEP10PKT MYLEX ES3210 PKT8232 PKT9232 "
        "PKT8000 LAN595 AT1500 AT1700 DK86965 HPPCLAN HPPCLANP NI5010 NI5210 NI6510 DEPCA ETHIIE 3C501 3C505 3C507 ZNOTE NE2 3C523 NI9210 UBNICPS2 TIARA ")
# cards without a known safe way to recognise them: loaded by hand, see disk/NET/MANUAL.TXT
MANUAL = "AQUILA CTRONDNI DAVIDSYS DE600 DK86960 EN301 EXOS205 ISOLAN ISOLINK KODIAK8 KODIAK16 KODIAKK NCRET105 NTI16 TCENET UBNICPC VAXMATE PKT8016 AR450 WAVEAT NOTEPORT CE3PD PKTPWR"
FILES = {  # place on the floppy: source
    "DOS/HIMEMX.EXE": VENDOR + "/dos/HimemX.exe", "DOS/RDISK.COM": VENDOR + "/dos/RDISK.COM",
    "NET/NETDET.COM": B + "NETDET.COM", "NET/C90XPKT.COM": B + "C90XPKT.COM", "NET/C59XPKT.COM": B + "C59XPKT.COM", "NET/E100P.COM": B + "E100P.COM", "NET/E1000P.COM": B + "E1000P.COM",
    "NET/PUPPET.COM": B + "PUPPET.COM", "NET/DRVFIX.COM": B + "DRVFIX.COM", "NET/3C509.COM": D + "3C509116.COM",
    **{f"NET/{n}.COM": f"{D}{n}.COM" for n in (AUTO + MANUAL).split()}, "NET/ATT.COM": D + "AT&T.COM", "NET/ATT_LP.COM": D + "AT&T_LP.COM",
    **{f"NET/{n}.EXE": f"{M}{n.lower()}.exe" for n in "DHCP FTP HTGET PING PKTTOOL".split()}}
KEEP = "FDISK.EXE FORMAT.EXE SYS.COM MEM.EXE FC.EXE ATTRIB.COM MORE.EXE XCOPY.EXE".split()  # from the FreeDOS floppy

def m(img, cmd, *a, **k):
    return subprocess.run([cmd, "-i", img, *a], env=ENV, check=True, capture_output=True, **k).stdout
def put(img, name, data):
    m(img, "mcopy", "-o", "-", "::" + name, input=data)

def build(img, extra={}):
    get = lambda n: m(BASE, "mtype", "::" + n)
    dos = {"DOS/" + n: get("FREEDOS/BIN/" + n) for n in KEEP} | {"COMMAND.COM": get("FREEDOS/BIN/COMMAND.COM")}
    shutil.copyfile(BASE, img)
    m(img, "mdeltree", "::FREEDOS"); m(img, "mdel", "::SETUP.BAT", "::FDAUTO.BAT", "::FDCONFIG.SYS")
    m(img, "mlabel", "::PUPPET")
    for d in ("DOS", "NET"): m(img, "mmd", "::" + d)
    for n, data in dos.items(): put(img, n, data)
    for base, _, names in os.walk(ROOT + "/disk"):
        for n in sorted(names):
            if n.startswith("."): continue
            p = os.path.join(base, n)
            put(img, os.path.relpath(p, ROOT + "/disk"), open(p, "rb").read().replace(b"\r\n", b"\n").replace(b"\n", b"\r\n"))
    for n, src in FILES.items(): put(img, n, open(src, "rb").read())
    for n, data in extra.items(): put(img, n, data)

if __name__ == "__main__":
    img = sys.argv[1] if len(sys.argv) > 1 else B + "puppet.img"
    build(img)
    print(img, m(img, "mdir", "::").decode().strip().splitlines()[-1].strip())
