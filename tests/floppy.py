"""Buduje dyskietki testowe (mtools) i odczytuje z nich pliki."""
import os, subprocess, shutil
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE = os.environ.get("PUPPET_CACHE", ROOT + "/.cache")  # emulatory i pliki robocze testow
VENDOR = ROOT + "/vendor"
ENV = dict(os.environ, MTOOLS_SKIP_CHECK="1", MTOOLS_NO_VFAT="1")

def _m(img, cmd, *a, check=True):
    return subprocess.run([cmd, "-i", img, *a], env=ENV, check=check, capture_output=True)

def build(img, files, autoexec):
    """files: {nazwa_na_dyskietce: sciezka | bytes}"""
    base = VENDOR + "/dos/x86BOOT.img"
    shutil.copyfile(base, img)
    _m(img, "mdel", "::setup.bat", check=False)
    _m(img, "mdel", "::fdauto.bat", "::fdconfig.sys", check=False)
    listing = _m(img, "mdir", "-b", "-/", "::freedos").stdout.decode().split()
    junk = [f for f in listing if not f.endswith("/") and not f.lower().endswith("command.com")]
    if junk: _m(img, "mdel", *junk, check=False)
    txt = {"FDCONFIG.SYS": "FILES=20\nBUFFERS=20\nSHELL=\\FREEDOS\\BIN\\COMMAND.COM \\FREEDOS\\BIN /E:1024 /P=\\FDAUTO.BAT\n",
           "MTCP.CFG": f"PACKETINT 0x60\nHOSTNAME PUPPET\nMTU {os.environ.get('MTU', 576)}\n", "FDAUTO.BAT": autoexec}
    allf = {k: v.replace("\n", "\r\n").encode() for k, v in txt.items()} | files
    for name, src in allf.items():
        data = src if isinstance(src, bytes) else open(src, "rb").read()
        subprocess.run(["mcopy", "-i", img, "-o", "-", "::" + name], input=data, env=ENV, check=True, capture_output=True)

def read(img, name):
    r = _m(img, "mtype", "::" + name, check=False)
    return r.stdout if r.returncode == 0 else b""
