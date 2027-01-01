#!/usr/bin/env python3
"""Buduje dyskietke 1,44 MB: build/puppet.img (albo sciezka z pierwszego argumentu).
--bez-klucza: obraz do publikacji, z miejscem na klucz zamiast klucza (wpisuje go: remote/puppet.py klucz OBRAZ)."""
import os, secrets, shutil, subprocess, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VENDOR = ROOT + "/vendor"  # FreeDOS, mTCP i gotowe sterowniki, zob. vendor/README.md
ENV = dict(os.environ, MTOOLS_SKIP_CHECK="1", MTOOLS_NO_VFAT="1")
BASE = VENDOR + "/dos/x86BOOT.img"
D, M, B = VENDOR + "/drivers/", VENDOR + "/mtcp/", ROOT + "/build/"
FILES = {  # miejsce na dyskietce: zrodlo
    "DOS/HIMEMX.EXE": VENDOR + "/dos/HimemX.exe", "DOS/RDISK.COM": VENDOR + "/dos/RDISK.COM",
    "NET/NETDET.COM": B + "NETDET.COM", "NET/C90XPKT.COM": B + "C90XPKT.COM", "NET/C59XPKT.COM": B + "C59XPKT.COM", "NET/E100P.COM": B + "E100P.COM", "NET/E1000P.COM": B + "E1000P.COM",
    "NET/PUPPET.COM": B + "PUPPET.COM", "NET/3C509.COM": D + "3C509116.COM",
    **{f"NET/{n}.COM": f"{D}{n}.COM" for n in "RTSPKT NE2000 NE1000 PCNTPK DC C83815 DM9PCIPD E1000PKT SMC_WD 3C503 NE2100 EXP16 EPROPKT TERMIN".split()},
    **{f"NET/{n}.EXE": f"{M}{n.lower()}.exe" for n in "DHCP FTP HTGET PING PKTTOOL".split()}}
KEEP = "FDISK.EXE FORMAT.EXE SYS.COM MEM.EXE FC.EXE ATTRIB.COM MORE.EXE XCOPY.EXE".split()  # z dyskietki FreeDOS

KEY = os.environ.get("PUPPET_KEY", ROOT + "/klucz.txt")  # wspolny dla dyskietki i serwera na Macu, poza repozytorium
NOKEY = "TU-WPISZ-32-CYFRY-SZESNASTKOWE--"  # tyle znakow co klucz, agent uznaje to za brak klucza; ten sam tekst jest w remote/puppet.py
def key():
    if not os.path.exists(KEY):
        with open(os.open(KEY, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w") as f: f.write(secrets.token_hex(16) + "\n")
        print("Nowy klucz zdalnego sterowania:", KEY)
    return open(KEY).read().strip()

def m(img, cmd, *a, **k):
    return subprocess.run([cmd, "-i", img, *a], env=ENV, check=True, capture_output=True, **k).stdout
def put(img, name, data):
    m(img, "mcopy", "-o", "-", "::" + name, input=data)

def build(img, extra={}, nokey=False):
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
    put(img, "NET/KLUCZ.TXT", ((NOKEY if nokey else key()) + "\r\n").encode())
    for n, src in FILES.items(): put(img, n, open(src, "rb").read())
    for n, data in extra.items(): put(img, n, data)

if __name__ == "__main__":
    a = [x for x in sys.argv[1:] if x != "--bez-klucza"]; img = a[0] if a else B + "puppet.img"
    build(img, nokey="--bez-klucza" in sys.argv)
    print(img, m(img, "mdir", "::").decode().strip().splitlines()[-1].strip())
