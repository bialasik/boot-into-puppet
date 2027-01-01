"""Remote control on the unchanged floppy (QEMU). remote.py [case ...]
The card goes after a colon: remote.py basics:3c595"""
import json, os, random, socket, subprocess, sys, threading, time, traceback, zlib, struct
from concurrent.futures import ThreadPoolExecutor
H = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [H, H + "/../remote"]
import edge, emu, floppy, puppet
B = floppy.ROOT + "/build/"
DATA = random.Random(2).randbytes(70001)
def check(x, what):
    if not x: raise AssertionError(what)
def fails(f, typ=puppet.Error):
    try: f()
    except typ: return True
    raise AssertionError("this should have failed")

def basics(v, g):
    i = g.connect(); check(i.ip == "10.0.2.15" and i.tmp == "R:", vars(i)); check(i.irq != 255, "card IRQ not found")
    g.write("R:\\D.BIN", DATA); check(g.size("R:\\D.BIN") == len(DATA), "size"); check(g.read("R:\\D.BIN") == DATA, "file differs")
    r = g.run("dir a:\\net"); check(r["done"] and r["errorlevel"] == 0 and "PUPPET   COM" in r["output"], r)
    check(g.run("dir x:\\")["errorlevel"], "errorlevel"); check("XMS" in g.run("mem")["output"], "mem")
    check({"DOS", "NET", "KERNEL.SYS"} <= {e["name"] for e in g.listdir("A:\\*.*")}, "dir")
    fails(lambda: g.read("A:\\NOFILE.TXT"), puppet.DosError); fails(lambda: g.dos(0x4C00)); fails(lambda: g.intr(0x21, ax=0x0100))
    check("===" in g.run("cls\nset Q====\nset")["output"], "several lines")
def keys(v, g):
    for raw in (False, True):
        g.keys("cls<ENTER>", raw); time.sleep(0.5); g.keys("echo Ab-1!@ (x) {y} \\/;:'\" zZ_+=~?", raw); g.keys("<LEFT><LEFT><DEL>Q<END>.<ENTER>", raw); time.sleep(0.5)
        check("\nAb-1!@ (x) {y} \\/;:'\" zZ_+=Q?." in g.screen(), (raw, g.screen()))
    g.keys("echo " + "0123456789" * 6 + "<ENTER>"); time.sleep(0.5); check("\n" + "0123456789" * 6 in g.screen(), "long text")
    g.keys("pause<ENTER>"); time.sleep(0.5); g.keys("<CTRL-C>"); time.sleep(0.5); check(g.at_prompt(), "after Ctrl-C")
def parallel(v, g):
    """HTGET on the same driver while the agent works non-stop."""
    port = emu.serve(); g.connect(); n = 0
    for _ in range(3):
        g.delete("R:\\F.BIN"); g.keys(f"htget -o R:\\F.BIN http://10.0.2.2:{port}/f.bin<ENTER>"); time.sleep(0.2); end = time.time() + 40
        while time.time() < end:
            g.screen(); g.stat(); g.write("R:\\X.BIN", DATA[:3000]); check(g.read("R:\\X.BIN") == DATA[:3000], "agent file"); n += 1
            if g.at_prompt(): break
        check(g.read("R:\\F.BIN") == emu.PAYLOAD, "file from HTGET differs")
    check(n > 3, f"too few operations meanwhile: {n}")
def ftp(v, g):
    stop = []; err = []
    def background():
        try:
            while not stop: g.screen(); g.stat(); g.listdir("R:\\*.*")
        except Exception as e: err.append(e)
    g.connect(); t = threading.Thread(target=background); t.start()
    try: r = edge.ftp(v)
    finally: stop.append(1); t.join()
    check(not err, err); check(r, v.screen())
def graphics(v, g):
    g.write("R:\\GFX.COM", open(B + "GFX.COM", "rb").read())
    for t in "axce46":
        g.keys(f"R:\\GFX {t}<ENTER>"); time.sleep(3 if t != "c" else 4); check(g.text() is None, t); p, desc = g.screenshot(); w, h, a = decode(p)
        f = v.img + ".ppm"; v.mon(f'screendump "{f}"'); time.sleep(0.7); b = open(f, "rb").read(); os.remove(f)
        _, wh, _, px = b.split(b"\n", 3); W, Hh = map(int, wh.split()); sx, sy = W // w, Hh // h
        check(sx >= 1 and sy >= 1 and len(set(a[i:i + 3] for i in range(0, len(a), 3))) >= 2, (t, desc, W, Hh))
        wrong = sum(any(abs(a[(y * w + x) * 3 + k] - px[(y * sy * W + x * sx) * 3 + k]) > 4 for k in range(3)) for y in range(h) for x in range(0, w))
        check(wrong == 0, f"mode {t} ({desc}): {wrong} pixels differ from QEMU {W}x{Hh}")
        g.keys("<ENTER>"); time.sleep(0.5); check(g.at_prompt(), t)
def decode(p):
    w, h = struct.unpack(">II", p[16:24]); i = p.index(b"IDAT"); n = int.from_bytes(p[i - 4:i], "big"); d = zlib.decompress(p[i + 4:i + 4 + n]); k = w * 3 + 1
    return w, h, b"".join(d[y * k + 1:(y + 1) * k] for y in range(h))
def access(v, g):
    i = g.connect()
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(0.5); a = (g.host, g.port)
    def silent(p):
        s.sendto(p, a)
        try: return s.recv(2000) and False
        except TimeoutError: return True
    k = puppet.pack(puppet.KEYS, i.session, 1000, struct.pack("<H", 0x1E61)); s.sendto(k, a); check(s.recv(2000), "key"); s.sendto(k, a); check(s.recv(2000), "repeat"); g.seq = 1001
    time.sleep(0.2); check(g.screen().endswith("\\>a"), "a repeated packet typed the key twice: " + g.screen()[-20:])
    st = puppet.unpack((s.sendto(k, a), s.recv(2000))[1]); check(st[3] == puppet.SESSION, "old packet accepted")      # g was controlling in the meantime
    g.keys("b<BS>"); k2 = puppet.pack(puppet.KEYS, i.session, g.seq + 1, struct.pack("<H", 0x1F73)); s.sendto(k2, a); check(s.recv(2000), "key s"); k3 = puppet.pack(puppet.STAT, i.session, g.seq + 2); s.sendto(k3, a); check(s.recv(2000), "state")
    check(silent(k2), "old packet from the same sender"); g.keys("<BS>"); time.sleep(0.3)
    st = puppet.unpack((s.sendto(puppet.pack(puppet.KEYS, i.session ^ 1, 9000, b"b\x30"), a), s.recv(2000))[1]); check(st[3] == puppet.SESSION, "old session")
    for n in (0, 3, 20, 24, 500, 1400): s.sendto((b"PUP2" + random.randbytes(n))[:1400], a)
    check(g.screen().endswith("\\>a"), "screen"); g.keys("<ESC>"); basics(v, g)
def netup(v, g):
    a = g.connect().session; r = g.run("netup", 60); check(r["done"] and g.info.session != a, r); basics(v, g)
    check("new address" in g.run("puppet")["output"], "refresh"); free = lambda: g.intr(0x21, ax=0x4800, bx=0xffff).bx
    w = free(); v.type("puppet /u\n"); time.sleep(1); g.info = None; fails(lambda: g.connect(1), puppet.Offline)
    v.type("puppet\n"); time.sleep(1.5); basics(v, g); check(abs(free() - w) < 16, "memory leak")
def hung(v, g):
    g.write("R:\\GFX.COM", open(B + "GFX.COM", "rb").read()); g.keys("R:\\GFX z<ENTER>"); time.sleep(1); check(g.program()[0] == "GFX", g.program()); check("GFX z" in g.screen(), "screen"); fails(lambda: g.run("dir"))
    check(g.size("A:\\KERNEL.SYS") == 46485, "DOS behind a loop"); check(g.reboot(wait=60), "restart"); time.sleep(2); basics(v, g)
def waiting(v, g):
    """Programs waiting for a key: DOS busy (PAUSE), BIOS, a command over its time limit."""
    r = g.run("pause", 2); check(not r["done"] and "~P" in r["screen"], r); g.write("R:\\W.TXT", b"abc"); check(g.read("R:\\W.TXT") == b"abc", "file during PAUSE")
    g.keys("<ENTER>"); time.sleep(0.5); check(g.at_prompt(), "prompt"); g.keys("ftp 10.0.2.2<ENTER>"); time.sleep(1); g.screen(); g.keys("<CTRL-C>"); time.sleep(1); g.keys("<ESC>")
def loss(v, g):
    """Every fourth packet is lost, every tenth arrives twice."""
    R = random.Random(5); s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("127.0.0.1", 0)); o = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); target = (g.host, g.port); who = []
    def there():
        while True:
            d, a = s.recvfrom(2000); who[:] = [a]
            for _ in range(0 if R.random() < .25 else 2 if R.random() < .1 else 1): o.sendto(d, target)
    def back():
        while True:
            try: d = o.recv(2000)
            except OSError: time.sleep(0.01); continue
            for _ in range(0 if R.random() < .25 else 2 if R.random() < .1 else 1): s.sendto(d, who[0])
    o.bind(("127.0.0.1", 0)); [threading.Thread(target=f, daemon=True).start() for f in (there, back)]
    z = puppet.Agent("127.0.0.1", s.getsockname()[1]); z.connect(10); z.write("R:\\G.BIN", DATA[:30000]); check(z.read("R:\\G.BIN") == DATA[:30000], "file")
    for i in range(12): z.keys(chr(97 + i), False)
    time.sleep(0.3); check(z.screen().endswith("\\>abcdefghijkl"), z.screen()[-30:])
def cable(v, g):
    """Direct cable, no DHCP: the agent at its fixed address answers ARP and the broadcast search, and only private senders."""
    check(v.wait("Fixed address: 169.254.1.200", "169.254.1.200, UDP port 19930", "A:\\>", t=70), "start")
    me = bytes.fromhex("020000000001"); ip = socket.inet_aton("169.254.7.7"); on = socket.inet_aton("169.254.1.200"); s = v.cable; s.settimeout(3)
    def frame(f, good):
        s.sendto(f.ljust(60, b"\0"), ("127.0.0.1", v.pv))
        while True:
            r = s.recv(2000)
            if good(r): return r
    arp = frame(b"\xff" * 6 + me + bytes.fromhex("08060001080006040001") + me + ip + bytes(6) + on, lambda r: r[12:14] == b"\x08\x06" and r[20:22] == b"\0\2"); check(arp[:6] == me and arp[28:32] == on and arp[38:42] == ip and arp[22:28] == arp[6:12], arp.hex())
    def hello(to_mac, target, src=ip, data=b"12345678", csum=None):
        d = puppet.pack(puppet.HELLO, 0, 0, data); u = struct.pack(">HHHH", 5555, puppet.PORT, 8 + len(d), 0) + d
        c = edge.csum(src + target + struct.pack(">HH", 17, len(u)) + u + bytes(len(u) % 2)) if csum is None else csum; u = u[:6] + c + u[8:]
        h = struct.pack(">BBHHHBBH4s4s", 0x45, 0, 20 + len(u), 1, 0, 64, 17, 0, src, target); return to_mac + me + b"\x08\0" + h[:10] + edge.csum(h) + h[12:] + u
    ours = lambda r: r[23:24] == b"\x11" and r[36:38] == struct.pack(">H", 5555)
    def ignored(f):
        s.settimeout(0.7)
        try: frame(f, ours); return False
        except TimeoutError: return True
        finally: s.settimeout(3)
    lan = [socket.inet_aton(x) for x in ("169.254.7.7", "10.1.2.3", "192.168.0.9", "172.16.0.1", "172.31.255.1")]; foreign = [socket.inet_aton(x) for x in ("8.8.8.8", "172.15.0.1", "172.32.0.1", "192.169.0.1", "169.253.0.1", "11.0.0.1")]
    for to_mac, target, src, csum in [(b"\xff" * 6, socket.inet_aton("169.254.255.255"), ip, None), (arp[6:12], on, ip, b"\0\0")] + [(arp[6:12], on, x, None) for x in lan]:
        r = frame(hello(to_mac, target, src, csum=csum), ours); k = 14 + int.from_bytes(r[16:18], "big"); n = puppet.unpack(r[42:k])
        check(r[:6] == me and r[26:30] == on and r[30:34] == src and edge.csum(r[14:34]) == b"\0\0" and n and n[4][:8] == b"12345678" and puppet.Info(n[4][8:]).ip == "169.254.1.200", r.hex())
        check(r[40:42] != b"\0\0" and edge.csum(r[26:34] + b"\0\x11" + r[38:40] + r[34:k] + bytes(k % 2)) == b"\0\0", "UDP checksum in the reply: " + r.hex())
    for x in foreign: check(ignored(hello(arp[6:12], on, x)), "accepted a command from outside the internal network: " + socket.inet_ntoa(x))
    check(ignored(hello(arp[6:12], on, csum=b"\x12\x34")), "accepted a damaged packet"); f = hello(arp[6:12], on); check(ignored(f[:-1] + b"9"), "accepted a modified packet")
    check(frame(f, ours), "no answer after the rejected packets")
    p = puppet.pack(puppet.POKE, puppet.Info(n[4][8:]).session, 1, struct.pack("<HH", 0x40, 0xF0) + b"abc"); u = struct.pack(">HHHH", 5555, puppet.PORT, 8 + len(p), 0) + p      # odd length
    c = edge.csum(ip + on + struct.pack(">HH", 17, len(u)) + u + bytes(len(u) % 2)); r = frame(hello(arp[6:12], on)[:14] + _ip(ip, on, u[:6] + c + u[8:]), ours); check(len(u) % 2 and puppet.unpack(r[42:])[2:4] == (puppet.POKE | 0x80, puppet.OK), r.hex())
def _ip(a, b, u): h = struct.pack(">BBHHHBBH4s4s", 0x45, 0, 20 + len(u), 1, 0, 64, 17, 0, a, b); return h[:10] + edge.csum(h) + h[12:] + u
def find(v, g):
    saved = puppet._interfaces; puppet._interfaces = lambda: [("lo0", "127.0.0.1", "127.0.0.1")]
    try: f = puppet.discover(1.5, g.port); check(list(f) == ["127.0.0.1"] and f["127.0.0.1"].ip == "10.0.2.15", f)
    finally: puppet._interfaces = saved
def two(v, g):
    """Two computers take turns, then work at the same time. Neither gets the other one's result and no operation is lost silently."""
    d = puppet.Agent(g.host, g.port); g.connect(); d.connect()
    for i in range(10):
        for a, z in ((g, "a"), (d, "b")): a.keys(z)
    time.sleep(0.3); check(g.screen().endswith("\\>" + "ab" * 10), g.screen()[-30:]); g.keys("<ESC>")
    for i in range(4): g.write("R:\\G.BIN", DATA[i:5000 + i]); d.write("R:\\D.BIN", DATA[i:7000 + i]); check(g.read("R:\\D.BIN") == DATA[i:7000 + i] and d.read("R:\\G.BIN") == DATA[i:5000 + i], "file")
    err = []; refused = [0]; n = [0]
    def work(a, f, k):
        R = random.Random(k); end = time.time() + 12
        while time.time() < end and not err:
            b = DATA[R.randrange(9000):][:R.randrange(1, 4000)]
            try:
                a.write(f, b); x = a.read(f); n[0] += 1
                if x != b: err.append((f, len(b), len(x)))
            except puppet.Error as e: refused[0] += 1    # refusing loudly is fine, corrupting a file is not
    t = [threading.Thread(target=work, args=x) for x in ((g, "R:\\G.BIN", 1), (d, "R:\\D.BIN", 2))]; [x.start() for x in t]; [x.join() for x in t]
    check(not err, err); check(n[0] >= 5, (n, refused)); print(f"   two: {n[0]} files, {refused[0]} refusals"); time.sleep(0.5); basics(v, puppet.Agent(g.host, g.port))
def mcp(v, g):
    """The whole MCP server as a separate process, the way Claude starts it."""
    p = subprocess.Popen([sys.executable, floppy.ROOT + "/remote/mcp_server.py"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env=dict(os.environ, PUPPET_HOST=g.host, PUPPET_PORT=str(g.port))); n = 0
    def rpc(m, **k):
        nonlocal n; n += 1; p.stdin.write(json.dumps(dict(jsonrpc="2.0", id=n, method=m, params=k)) + "\n"); p.stdin.flush(); r = json.loads(p.stdout.readline()); check(r["id"] == n, r); return r.get("result") or r
    def t(name, wrong=False, **a): r = rpc("tools/call", name=name, arguments=a); check(r.get("isError") == wrong, r); return "\n".join(c.get("text", c["type"]) for c in r["content"])
    def has(x, *w): check(all(i in x for i in w), x)
    try:
        check(rpc("initialize", protocolVersion="2025-06-18", capabilities={}, clientInfo={})["serverInfo"]["name"] == "puppet", "init"); p.stdin.write('{"jsonrpc":"2.0","method":"notifications/initialized"}\n'); check(len(rpc("tools/list")["tools"]) == 11, "list")
        has(t("pc_info"), "MAC ", "waiting for a command", "R:"); has(t("pc_screen"), "Network is up", "cursor"); has(t("pc_run", command="ver"), "Exit code: 0", "FreeCom"); has(t("pc_list", path="A:/NET"), "PUPPET.COM")
        t("pc_write_file", path="R:\\A.TXT", text="Zażółć\nabc"); has(t("pc_read_file", path="R:\\A.TXT"), "abc"); has(t("pc_read_file", path="A:\\NET\\PUPPET.COM"), "Binary file", "PKT DRVR"); has(t("pc_read_file", True, path="R:\\NIC"), "file not found")
        f = v.img + ".bin"; open(f, "wb").write(DATA); t("pc_upload", local_path=f, path="R:\\D.BIN"); has(t("pc_download", True, path="R:\\D.BIN", local_path=f), "already exists"); os.remove(f); t("pc_download", path="R:\\D.BIN", local_path=f); check(open(f, "rb").read() == DATA, "file"); os.remove(f)
        t("pc_upload", local_path=B + "GFX.COM", path="R:\\GFX.COM"); has(t("pc_keys", text="r:\\gfx a<ENTER>", wait=3), "320x200", "image"); has(t("pc_run", True, command="dir"), "not waiting for a command"); t("pc_keys", text=" "); has(t("pc_wait"), "waiting for a command")
        has(t("pc_run", command="pause", timeout=1), "still running"); t("pc_keys", text=" "); has(t("pc_reboot", timeout=60), "back up"); has(t("pc_wait", text="(RAM) or", timeout=20), "Found."); has(t("pc_info"), "waiting for a command"); t("pc_keys", True); check("error" in rpc("nonsense"), "error")
    finally: p.stdin.close(); p.wait(5)
CARDS = "rtl8139 ne2k_pci pcnet tulip i82559c e1000 +e1000-82544gc e1000-82543gc ne2k_isa,irq=9,iobase=0x300 3c590 3c595 3c515 epro10p".split()
CASES = [f"basics:{k}" for k in CARDS] + [f"parallel:{k}" for k in ("rtl8139", "ne2k_pci", "pcnet", "i82559c", "3c595", "e1000", "epro10p", "tulip")] + \
    [f"{n}:rtl8139" for n in ("keys", "ftp", "graphics", "access", "netup", "hung", "waiting", "loss", "mcp", "find")] + ["loss:3c590", "ftp:ne2k_pci", "hung:3c595", "netup:e1000", "two:rtl8139", "two:3c595", "mcp:3c595", "cable:rtl8139", "cable:3c590", "cable:pcnet"]
def run(c):
    n, _, k = c.partition(":"); k = k or "rtl8139"; t = time.time(); p = edge.freeport(); net = edge.NET(k.lstrip("+"), f",hostfwd=udp:127.0.0.1:{p}-:19930")
    if n == "cable":
        o = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); o.bind(("127.0.0.1", 0)); net = (*edge.cable(p, o.getsockname()[1]), "-device", k + ",netdev=n")
    v = edge.VM("z-" + "".join(x if x.isalnum() else "_" for x in c), *net)
    try:
        if n == "cable": v.cable, v.pv = o, p
        else: check(v.wait("Network is up", "A:\\>", t=60), "start")
        globals()[n](v, puppet.Agent("127.0.0.1", p)); return c, None, time.time() - t, ""
    except Exception as e: return c, "".join(traceback.format_exception(e, limit=-3))[-900:], time.time() - t, v.screen()[-900:]
    finally: v.close()
if __name__ == "__main__":
    with ThreadPoolExecutor(int(os.environ.get("WORKERS", 9))) as ex: R = list(ex.map(run, sys.argv[1:] or CASES))
    for c, e, t, _ in R: print(f"{c:42}{'FAIL' if e else 'OK'}  {t:.0f}s")
    for c, e, _, s in R:
        if e: print(f"##### {c}\n{e}\n--- screen\n{s}")
    sys.exit(any(r[1] for r in R))
