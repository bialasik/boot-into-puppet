"""Edge cases on the unchanged floppy build/puppet.img (QEMU). The screen is read from memory, keys go through the monitor.
edge.py [name ...]   V=1 shows the screens"""
import os, shutil, socket, socketserver, subprocess, sys, threading, time
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import emu, floppy
TMP = floppy.CACHE + "/edge"; os.makedirs(TMP, exist_ok=True)
STORED = {}

class Ftp(socketserver.StreamRequestHandler):
    """Minimal FTP server: login, PASV, RETR, STOR, LIST."""
    def handle(s):
        say = lambda t: s.wfile.write((t + "\r\n").encode())
        say("220 test"); ls = None
        for line in s.rfile:
            c, _, a = line.decode("latin1").strip().partition(" "); c = c.upper()
            if c == "USER": say("331 password")
            elif c == "PASS": say("230 ok" if a == "secret" else "530 wrong password")
            elif c == "PASV":
                ls = socket.create_server(("127.0.0.1", 0)); p = ls.getsockname()[1]
                say(f"227 Entering Passive Mode (10,0,2,2,{p >> 8},{p & 255})")
            elif c in ("RETR", "STOR", "LIST", "NLST"):
                say("150 data"); d, _ = ls.accept()
                if c == "RETR": d.sendall(emu.PAYLOAD)
                elif c == "STOR":
                    b = b""
                    while x := d.recv(65536): b += x
                    STORED[a.upper()] = b
                else: d.sendall(b"-rw-r--r-- 1 a a 150000 Jan 1 00:00 f.bin\r\n")
                d.close(); ls.close(); say("226 done")
            elif c == "QUIT": say("221 bye"); return
            elif c == "SYST": say("215 UNIX Type: L8")
            elif c == "PWD": say('257 "/"')
            else: say("200 ok")

KEYS = {" ": "spc", ".": "dot", "\\": "backslash", ":": "shift-semicolon", "-": "minus", "\n": "ret", "/": "slash", ">": "shift-dot"}
class VM:
    def __init__(s, name, *dev, mem=16, ro=False, machine="pc"):
        s.img = f"{TMP}/{name}.img"; s.scr = f"{TMP}/{name}.scr"; shutil.copyfile(floppy.ROOT + "/build/puppet.img", s.img)
        s.p = subprocess.Popen([*emu.qemucmd(" ".join(dev)), "-M", machine, "-m", str(mem), "-display", "none", "-boot", "a", "-monitor", "stdio", "-nic", "none",
            "-drive", f"file={s.img},format=raw,if=floppy" + (",readonly=on" if ro else ""), *dev], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    def mon(s, c): s.p.stdin.write((c + "\n").encode()); s.p.stdin.flush()
    def screen(s):
        try: os.remove(s.scr)
        except FileNotFoundError: pass
        s.mon(f'pmemsave 0xb8000 4000 "{s.scr}"')
        for _ in range(40):
            time.sleep(0.05)
            if os.path.exists(s.scr) and os.path.getsize(s.scr) == 4000: break
        else: return ""
        b = open(s.scr, "rb").read()[::2].decode("latin1")
        return "\n".join(x for x in (b[i:i + 80].rstrip() for i in range(0, 2000, 80)) if x)
    def wait(s, *what, t=45):
        end = time.time() + t
        while time.time() < end:
            x = s.screen()
            if all(w in x for w in what[:-1]) and x.endswith(what[-1]): return x
            time.sleep(0.3)
        return None
    def type(s, text):
        for c in text: s.mon("sendkey " + KEYS.get(c, c if not c.isupper() else "shift-" + c.lower()) + " 20"); time.sleep(0.04)
    def close(s): s.p.terminate(); s.p.wait(5)

NET = lambda d, extra="": ("-netdev", "user,id=n" + extra, "-device", d + ",netdev=n")
def nocard(v): return bool(v.wait("No supported network card", "No network", "A:\\>"))
def ok(v): return bool(v.wait("Network is up", "A:\\>"))
def ro(v): return bool(v.wait("Network is up", "Save files to R:", "A:\\>"))
def ftp(v):
    if not ok(v): return False
    srv = socketserver.ThreadingTCPServer(("127.0.0.1", 0), Ftp); srv.daemon_threads = True
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    v.type(f"ftp -port {srv.server_address[1]} 10.0.2.2\n")
    for prompt, text in ((":", "me\n"), (":", "secret\n"), (">", "binary\n"), (">", "get f.bin r:\\f.bin\n"), (">", "put r:\\f.bin sent.bin\n"), (">", "quit\n")):
        time.sleep(1.5)
        if not v.wait(prompt, t=15): return False
        v.type(text)
    time.sleep(1); return bool(v.wait("A:\\>", t=10)) and STORED.get("SENT.BIN") == emu.PAYLOAD
def csum(b):
    x = sum(int.from_bytes((b + b"\0")[i:i + 2], "big") for i in range(0, len(b) + len(b) % 2, 2)); x = (x >> 16) + (x & 65535); return (~(x + (x >> 16)) & 65535).to_bytes(2, "big")
def peer(ip, port_vm):
    """Computer at the other end of the cable: answers ARP and ping, has no DHCP. Returns (socket, list of DHCP requests seen)."""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("127.0.0.1", 0)); me = bytes.fromhex("020000000001"); ip = socket.inet_aton(ip); seen = []
    def loop():
        while True:
            try: f = s.recv(2000)
            except OSError: return
            out = None
            if f[12:14] == b"\x08\x06" and f[20:22] == b"\0\1" and f[38:42] == ip: out = f[6:12] + me + f[12:20] + b"\0\2" + me + ip + f[22:32]
            elif f[12:14] == b"\x08\0" and f[23] == 17 and f[36:38] == b"\0\x43": seen.append(1)
            elif f[12:14] == b"\x08\0" and f[23] == 1 and f[34] == 8 and f[30:34] == ip:
                n = int.from_bytes(f[16:18], "big"); ic = b"\0\0\0\0" + f[38:14 + n]; out = f[6:12] + me + f[12:26] + f[30:34] + f[26:30] + ic[:2] + csum(ic) + ic[4:]
            if out: s.sendto(out.ljust(60, b"\0"), ("127.0.0.1", port_vm))
    threading.Thread(target=loop, daemon=True).start(); return s, seen
def cable(port_vm, port_peer): return ("-netdev", f"dgram,id=n,local.type=inet,local.host=127.0.0.1,local.port={port_vm},remote.type=inet,remote.host=127.0.0.1,remote.port={port_peer}")
def freeport():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("127.0.0.1", 0)); p = s.getsockname()[1]; s.close(); return p
def ping(v, ip):
    v.type(f"cls\nping {ip}\n"); return bool(v.wait("Packets sent: 4, Replies received: 4", "A:\\>", t=15))
def static(v):   # a card with spare drivers takes longer: each of them waits for DHCP
    if not v.wait("Fixed address: 169.254.1.200", "A:\\>", t=100) or not v.seen or not ping(v, "169.254.7.7"): return False
    v.type("static 169.254.9.9 255.255.0.0 169.254.7.7\n")   # address changed by hand
    if not v.wait("Fixed address: 169.254.9.9", "A:\\>", t=10) or not ping(v, "169.254.7.7"): return False
    v.type("netup\n"); time.sleep(3)                            # detection again with the driver already running
    return bool(v.wait("Fixed address: 169.254.1.200", "A:\\>", t=100)) and ping(v, "169.254.7.7")
def cable_in(v):   # boot without a cable: fixed address; once the cable is in, NETUP finds DHCP
    v.mon("set_link n off")
    if not v.wait("no link", "Fixed address: 169.254.1.200", "A:\\>", t=70): return False
    v.mon("set_link n on"); v.type("cls\nnetup\n"); return bool(v.wait("Network is up", "A:\\>", t=40))
def manual(v):   # a driver named by hand, then a name that does not exist, then detection again
    if not ok(v): return False
    v.type("cls\nnetup ne2000 0x60 5 0x300\n")
    if not v.wait("Network is up: ne2000", "A:\\>", t=40): return False
    v.type("cls\nnetup nosuch 0x60\n")
    if not v.wait("No network.", "MANUAL.TXT", "A:\\>", t=20): return False
    v.type("cls\nnetup\n"); return bool(v.wait("Network is up: NE2000", "A:\\>", t=40))
def manual_fixed(v):   # by hand on a cable without DHCP
    if not v.wait("Fixed address: 169.254.1.200", "A:\\>", t=60): return False
    v.type("cls\nnetup ne2000 0x60 5 0x300\n")
    return bool(v.wait("Fixed address: 169.254.1.200 mask 255.255.0.0 (ne2000)", "A:\\>", t=60)) and ping(v, "169.254.7.7")
CASES = {
    "manual": (manual, NET("ne2k_isa,irq=5,iobase=0x300"), dict(machine="isapc")), "manual-fixed": (manual_fixed, "ne2k_isa,irq=5,iobase=0x300", dict(machine="isapc")),
    "no-card": (nocard, (), {}), "no-card-isa": (nocard, (), dict(machine="isapc")),
    "4MB": (ok, NET("rtl8139"), dict(mem=4)), "2MB": (ok, NET("rtl8139"), dict(mem=2)), "64MB": (ok, NET("ne2k_pci"), dict(mem=64)),
    "write-protected": (ro, NET("rtl8139"), dict(ro=True)),
    "two-cards": (ok, ("-device", "rtl8139,addr=3", "-netdev", "user,id=n", "-device", "ne2k_pci,addr=4,netdev=n"), {}),
    "two-identical": (ok, ("-device", "i82557b,addr=3", "-netdev", "user,id=n", "-device", "i82557b,addr=4,netdev=n"), {}),
    "pci-and-isa": (ok, ("-device", "pcnet,addr=3", "-netdev", "user,id=n", "-device", "ne2k_isa,irq=9,iobase=0x300,netdev=n"), {}),
    "two-3com": (ok, ("-device", "3c595,addr=3,media=none", "-netdev", "user,id=n", "-device", "3c590,addr=4,netdev=n"), {}),
    "ftp": (ftp, NET("rtl8139"), {}), **{f"ftp-{d}": (ftp, NET(d), {}) for d in ("3c595", "e1000", "3c515", "epro10p")}, "cable-e1000": (cable_in, NET("e1000"), {}), "cable-82543": (cable_in, NET("e1000-82543gc"), {}), **{f"fixed-{d.split(',')[0]}": (static, d, {}) for d in ("rtl8139", "3c590", "i82559c", "ne2k_pci", "pcnet", "ne2k_isa,irq=9,iobase=0x300", "e1000", "3c515", "epro10p", "epro10")},
}
def run(n):
    f, dev, kw = CASES[n]; t = time.time()
    if f in (static, manual_fixed):
        pv = freeport(); sock, seen = peer("169.254.7.7", pv); dev = (*cable(pv, sock.getsockname()[1]), "-device", dev + ",netdev=n")
    v = VM(n, *dev, **kw)
    if f in (static, manual_fixed): v.seen = seen
    try: r = f(v); return n, r, time.time() - t, v.screen()
    finally: v.close()
if __name__ == "__main__":
    with ThreadPoolExecutor(10) as ex: R = list(ex.map(run, sys.argv[1:] or CASES))
    for n, r, t, _ in R: print(f"{n:18}{'OK' if r else 'FAIL'}  {t:.0f}s")
    for n, r, t, s in R:
        if not r or os.environ.get("V"): print(f"##### {n}\n{s[-1100:]}")
    sys.exit(not all(r[1] for r in R))
