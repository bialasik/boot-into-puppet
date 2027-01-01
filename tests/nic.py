"""Test karty: sterownik -> DHCP -> pobranie 150 KB i porownanie bajtow.
nic.py NAZWA EMULATOR:KARTA 'POLECENIE STEROWNIKA' [plik_sterownika]  (mozna podac kilka trojek rozdzielonych --)"""
import os, sys, time
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import emu, floppy
HELP = ("BMOFF", "EISASIG", "IRQ9", "NETDET")  # programy pomocnicze, nie sterowniki
def run(c, port):
    name, target, cmd = c[:3]; kind, card = target.split(":", 1); exe = [x.split()[0] for x in cmd.split(";") if x.split()[0] not in HELP][0]
    path = c[3] if len(c) > 3 else f"{floppy.VENDOR}/drivers/{exe}.COM"
    ip = "10.0.2.2"
    steps = "\n".join(x.strip() + " >>A:\\OUT.TXT" for x in cmd.split(";"))  # ';' rozdziela kolejne polecenia
    pre = "".join(f"HTGET -o A:\\F.BIN http://{ip}:{port}/f.bin >>A:\\OUT.TXT\n" for _ in range(int(os.environ.get("ROUNDS", 1)) - 1))
    bat = f"""@echo off
set Q=ZZ
set MTCPCFG=A:\\MTCP.CFG
echo START>A:\\OUT.TXT
{steps}
echo S-DRV>>A:\\OUT.TXT
DHCP -retries 2 -timeout 8 >>A:\\OUT.TXT
echo S-DHCP>>A:\\OUT.TXT
{pre}HTGET -o A:\\F.BIN http://{ip}:{port}/f.bin >>A:\\OUT.TXT
echo %Q%DONE>>A:\\OUT.TXT
"""
    img = f"{floppy.CACHE}/img/{name}.img"; os.makedirs(os.path.dirname(img), exist_ok=True)
    m = floppy.VENDOR + "/mtcp/"
    floppy.build(img, {exe + ".COM": path, "DHCP.EXE": m + "dhcp.exe", "HTGET.EXE": m + "htget.exe", **{h + ".COM": f"{floppy.ROOT}/build/{h}.COM" for h in HELP}}, bat)
    el = emu.qemu(img, card) if kind == "qemu" else emu.box(img, card, name, limit=int(os.environ.get("LIMIT", 55)))
    out = floppy.read(img, "OUT.TXT").decode("latin1"); got = floppy.read(img, "F.BIN")
    return name, got == emu.PAYLOAD, len(got), el, out
if __name__ == "__main__":
    cases, cur = [], []
    for a in sys.argv[1:] + ["--"]:
        if a == "--": cases.append(cur); cur = []
        else: cur.append(a)
    port = emu.serve()
    with ThreadPoolExecutor(int(os.environ.get("WORKERS", 4))) as ex: R = list(ex.map(lambda c: run(c, port), cases))
    for n, ok, l, el, out in R: print(f"{n:18}{'OK' if ok else 'BLAD'}  {l}/150000  {el:.0f}s")
    for n, ok, l, el, out in R:
        if not ok or os.environ.get("V"): print(f"##### {n}\n" + "\n".join(x for x in out.splitlines() if x.strip())[:1800])
    sys.exit(not all(r[1] for r in R))
