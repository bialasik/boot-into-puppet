"""Uruchamia obraz dyskietki z wlasnym FDAUTO.BAT i pokazuje pliki *.TXT. dbg.py EMULATOR:KARTA 'POLECENIE;POLECENIE'"""
import os, sys, re
from concurrent.futures import ThreadPoolExecutor
H = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [H, H + "/../tools"]
import emu, floppy, mkimage
def run(spec, cmds):
    kind, card = spec.split(":", 1); name = "g-" + re.sub(r"\W+", "_", spec + os.environ.get("TAG", "")); img = f"{floppy.CACHE}/img/{name}.img"
    bat = "@echo off\nset PATH=A:\\;A:\\NET;A:\\DOS\nset Q=ZZ\nset MTCPCFG=A:\\NET\\MTCP.CFG\n" + "".join(f"echo ^> {i}>>A:\\LOG.TXT\n{c.strip()} >>A:\\LOG.TXT\n" for i, c in enumerate(cmds.split(";"))) + "A:\\SCRDUMP\necho %Q%DONE>A:\\OUT.TXT\n"
    mkimage.build(img, {"FDAUTO.BAT": bat.replace("\n", "\r\n").encode(), **{n: open(f"{floppy.ROOT}/build/{n}", "rb").read() for n in os.environ.get("ADD", "SCRDUMP.COM").split()}})
    lim = int(os.environ.get("LIMIT", 25))
    if kind == "qemu": emu.qemu(img, card, limit=lim)
    elif kind == "isapc": emu.qemu(img, card, limit=lim, extra=("-M", "isapc"))
    else: emu.box(img, card, name, limit=lim)
    return spec, floppy.read(img, "LOG.TXT").decode("latin1"), floppy.read(img, "OUT.TXT"), floppy.read(img, "SCR.TXT").decode("latin1")
if __name__ == "__main__":
    a = sys.argv[1:]
    with ThreadPoolExecutor(8) as ex:
        for s, log, out, scr in ex.map(lambda p: run(*p), zip(a[::2], a[1::2])): print(f"##### {s} {'koniec' if out else 'ZAWIESZONE'}\n" + "\n".join(x.rstrip() for x in log.splitlines() if x.strip()) + ("\n--- ekran\n" + "\n".join(x.rstrip() for x in scr.splitlines() if x.strip()) if os.environ.get("SCR") else ""))
