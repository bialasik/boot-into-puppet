"""Test gotowej dyskietki: ten sam obraz na kazdej karcie, bez zadnych podpowiedzi.
disk.py EMULATOR:KARTA[,..][@zmienna=wartosc] ...   np.  disk.py qemu:rtl8139 box:3c905b
Sprawdza, czy po starcie dziala siec: pobranie 150 KB, porownanie bajtow i zdalne sterowanie. V=1 pokazuje ekran takze przy OK."""
import os, sys, re, random, threading, time
from concurrent.futures import ThreadPoolExecutor
H = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [H, H + "/../tools", H + "/../remote"]
import edge, emu, floppy, mkimage, puppet
def agent(port, img, wynik):
    """Zdalne sterowanie na tej samej karcie: plik w obie strony, ekran, potem klawisz konczacy PAUSE w TEST.BAT."""
    d = random.Random(3).randbytes(20000); end = time.time() + 70
    while time.time() < end and not wynik.get("stop"):
        try:
            g = puppet.Agent("127.0.0.1", port); g.connect(1); g.write("R:\\Z.BIN", d)
            if g.read("R:\\Z.BIN") != d: wynik["a"] = "plik sie rozni"; return
            while not g.at_prompt(): time.sleep(0.1)
            g.keys(" "); wynik["a"] = "ok" if "Zdalne sterowanie" in g.screen() or "PAUSE" in g.screen() or "key" in g.screen() else "ekran"; return
        except puppet.Error as e: wynik["a"] = str(e); time.sleep(0.3)
def run(spec, port):
    kind, card = spec.split(":", 1)
    bat = ("@echo off\r\nset Q=ZZ\r\nA:\\SCRDUMP\r\ncopy /Y %TMP%\\NIC.BAT A:\\NIC.TXT >NUL\r\n"
           f"if not \"%NETOK%\"==\"1\" goto k\r\nHTGET -o %TMP%\\F.BIN http://10.0.2.2:{port}/f.bin >NUL\r\ncopy /Y %TMP%\\F.BIN A:\\F.BIN >NUL\r\npause\r\n:k\r\necho %Q%DONE>A:\\OUT.TXT\r\n")
    name = "d-" + re.sub(r"\W+", "_", spec.replace("+", "wlasne_"))
    img = f"{floppy.CACHE}/img/{name}.img"; os.makedirs(os.path.dirname(img), exist_ok=True)
    tn = open(floppy.ROOT + "/disk/NET/TRYNIC.BAT").read()
    if not os.environ.get("FULL"): tn = tn.replace("-retries 3 -timeout 10", "-retries 1 -timeout 5")  # szybsza porazka; FULL=1 bez zmian
    eisa = {}
    if card.startswith(("3c592", "3c597")):  # BIOS w QEMU nie ma podpisu plyty EISA
        au = open(floppy.ROOT + "/disk/FDAUTO.BAT").read()
        eisa = {"FDAUTO.BAT": ("@echo off\nA:\\EISASIG\n" + au).replace("\n", "\r\n").encode(), "EISASIG.COM": open(floppy.ROOT + "/build/EISASIG.COM", "rb").read()}
    mkimage.build(img, {**eisa, "TEST.BAT": bat.encode(), "NET/TRYNIC.BAT": tn.replace("\n", "\r\n").encode(), "SCRDUMP.COM": open(floppy.ROOT + "/build/SCRDUMP.COM", "rb").read()})
    lim = int(os.environ.get("LIMIT", 55))
    fwd = edge.freeport(); w = {}; th = threading.Thread(target=agent, args=(fwd, img, w), daemon=True); th.start()
    if kind == "qemu": el = emu.qemu(img, card, limit=lim, fwd=fwd)
    elif kind == "isapc": el = emu.qemu(img, card, limit=lim, extra=("-M", "isapc"), fwd=fwd)
    else: el = emu.box(img, card, name, limit=lim, cards=f"\n[SLiRP Port Forwarding #1]\n0_protocol = udp\n0_external = {fwd}\n0_internal = 19930\n")
    w["stop"] = 1; th.join(5)
    t = lambda n: floppy.read(img, n).decode("latin1")
    cmd = t("NIC.TXT").split("\n"); got = floppy.read(img, "F.BIN")
    return spec, got == emu.PAYLOAD and w.get("a") == "ok", el, (cmd[1].strip() if len(cmd) > 1 else "-") + ("" if w.get("a") == "ok" else f"   [HTGET {'ok' if got == emu.PAYLOAD else 'zle'}, agent: {w.get('a')}]"), t("SCR.TXT")
if __name__ == "__main__":
    port = emu.serve()
    with ThreadPoolExecutor(int(os.environ.get("WORKERS", 5))) as ex: R = list(ex.map(lambda c: run(c, port), sys.argv[1:]))
    for s, ok, el, cmd, scr in R: print(f"{s:28}{'OK  ' if ok else 'BLAD'} {el:3.0f}s  {cmd}")
    for s, ok, el, cmd, scr in R:
        if not ok or os.environ.get("V"): print(f"##### {s}\n" + "\n".join(x.rstrip() for x in scr.splitlines() if x.strip())[-int(os.environ.get("TAIL", 700)):])
    sys.exit(not all(r[1] for r in R))
