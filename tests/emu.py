"""Runs the floppy in QEMU or 86Box and waits for the end marker in the image."""
import functools, glob, http.server, os, random, shutil, subprocess, threading, time
import floppy
ROOT, CACHE = floppy.ROOT, floppy.CACHE
BOX = CACHE + "/86box-7.0-beta/86Box.app/Contents/MacOS/86Box"
ROMS = os.environ.get("PUPPET_ROMS", "/Applications/86box/roms")
DONE = b"ZZDONE"
PAYLOAD = random.Random(1).randbytes(150000)

def serve():
    """HTTP server on a random loopback port; guests see it as 10.0.x.2."""
    www = CACHE + "/www"; os.makedirs(www, exist_ok=True)
    open(www + "/f.bin", "wb").write(PAYLOAD)
    class H(http.server.SimpleHTTPRequestHandler):
        def log_message(s, *a): pass
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(H, directory=www))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv.server_address[1]

def _wait(p, img, limit, tick=None):
    t = time.time()
    while time.time() - t < limit and p.poll() is None:
        time.sleep(0.5)
        if tick: tick(time.time() - t, p)
        if DONE in open(img, "rb").read(): break
    el = time.time() - t
    if p.poll() is None:
        p.terminate()
        try: p.wait(5)
        except subprocess.TimeoutExpired: p.kill(); p.wait()
    return el

OLD = ("hppclan", "hpplus", "ethiie", "smcultra", "lne390", "es3210", "ni5210", "ni5010", "ni6510", "attlan", "3c505", "3c507", "at1700", "dk86965")  # tests/qemu/oldisa.c
OWN = CACHE + "/qemu-src/qemu-11.2.0/build/qemu-system-i386"  # our own build (tests/qemu/build.sh)
def qemucmd(dev):
    """Start of the command: the regular QEMU, or ours when only it has the card or the name starts with '+'."""
    return [OWN, "-L", CACHE + "/qemu-src/qemu-11.2.0/pc-bios"] if dev[:1] == "+" or any(x in dev for x in ("3c5", "epro10", "82543") + OLD) else ["qemu-system-i386"]
def qemu(img, dev, limit=45, extra=(), fwd=""):
    d = dev.lstrip("+") + ",netdev=n" + ("" if dev.startswith(("ne2k_isa", "3c592", "3c597", "3c515", "epro10") + OLD) else ",romfile=")
    p = subprocess.Popen([*qemucmd(dev), "-m", "16", "-display", "none", "-boot", "a", "-drive", f"file={img},format=raw,if=floppy",
        "-netdev", "user,id=n" + (f",hostfwd=udp:127.0.0.1:{fwd}-:19930" if fwd else ""), "-device", d, *extra], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return _wait(p, img, limit)

CFG = """[General]
confirm_exit = 0
confirm_reset = 0
vid_renderer = qt_software

[Machine]
machine = {machine}
cpu_family = {cpu}
cpu_speed = {mhz}000000
cpu_multi = 4
cpu_use_dynarec = 1
fpu_type = internal
mem_size = 16384
time_sync = local

[Video]
gfxcard = {video}

[Sound]
sndcard = none

[Network]
net_01_card = {card}
net_01_link = 0
net_01_net_type = slirp

[Floppy and CD-ROM drives]
fdd_01_type = 35_2hd
fdd_01_turbo = 1
fdd_01_fn = {img}
fdd_02_type = none
{cards}
"""
SECT = {"3c503": "3Com EtherLink II", "3c509b": "3Com EtherLink III ISA (3C509B)", "pcnetisa": "AMD PCnet-ISA", "ne1k": "NE1000 Compatible",
    "ne2k": "NE2000 Compatible", "novell_ne2k": "Novell NE2000", "novell_ne2100": "Novell NE2100", "wd8003e": "Western Digital WD8003E",
    "wd8003eb": "Western Digital WD8003EB", "wd8013ebt": "Western Digital WD8013EBT",
    "3c501": "3Com EtherLink (3c500/3c501)", "de202": "DEC DE-202 EtherWorks Turbo TP/BNC"}
def jumpers(spec):
    """'ne2k[irq=5,base=0320]' -> (card, 86Box configuration section with the jumpers)"""
    card, _, opt = spec.partition("[")
    return card, (f"\n[{SECT[card]} #1]\n" + "\n".join(o.replace("=", " = ") for o in opt.rstrip("]").split(",")) + "\n") if opt else ""
def box(img, card, name, limit=90, machine="fw6400gx", cpu="pentium2_deschutes", mhz=400, video="vga", cards="", tick=None):
    card, j = jumpers(card); cards += j
    vm = f"{CACHE}/vm/{name}"; os.makedirs(vm + "/nvr", exist_ok=True)
    for f in glob.glob(f"{ROOT}/tests/86box/nvr/*"): shutil.copy(f, vm + "/nvr/")  # configured CMOS
    open(vm + "/86box.cfg", "w").write(CFG.format(machine=machine, cpu=cpu, mhz=mhz, video=video, card=card, img=img, cards=cards))
    p = subprocess.Popen([BOX, "-P", vm, "-R", ROMS, "-N", "-O", CACHE + "/vm/global.cfg", "-L", vm + "/log.txt", "--window_x", "40", "--window_y", "60"] + ([] if os.environ.get("REALTIME") else ["--fast-forward"]),
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return _wait(p, img, limit, tick)
