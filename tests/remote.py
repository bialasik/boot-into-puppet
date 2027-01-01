"""Zdalne sterowanie na niezmienionej dyskietce (QEMU). remote.py [przypadek ...]   V=1 pokazuje ekrany
Karta po dwukropku: remote.py podstawy:3c595"""
import json, os, random, socket, subprocess, sys, threading, time, traceback, zlib, struct
from concurrent.futures import ThreadPoolExecutor
H = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [H, H + "/../remote"]
import edge, emu, floppy, puppet
B = floppy.ROOT + "/build/"
DANE = random.Random(2).randbytes(70001)
def sprawdz(x, co):
    if not x: raise AssertionError(co)
def blad(f, typ=puppet.Error):
    try: f()
    except typ: return True
    raise AssertionError("powinno sie nie udac")

def podstawy(v, g):
    i = g.connect(); sprawdz(i.ip == "10.0.2.15" and i.tmp == "R:", vars(i)); sprawdz(i.irq != 255, "nie znalazl IRQ karty")
    g.write("R:\\D.BIN", DANE); sprawdz(g.size("R:\\D.BIN") == len(DANE), "rozmiar"); sprawdz(g.read("R:\\D.BIN") == DANE, "plik sie rozni")
    r = g.run("dir a:\\net"); sprawdz(r["done"] and r["errorlevel"] == 0 and "PUPPET   COM" in r["output"], r)
    sprawdz(g.run("dir x:\\")["errorlevel"], "errorlevel"); sprawdz("XMS" in g.run("mem")["output"], "mem")
    sprawdz({"DOS", "NET", "KERNEL.SYS"} <= {e["name"] for e in g.listdir("A:\\*.*")}, "dir")
    blad(lambda: g.read("A:\\NIEMA.TXT"), puppet.DosError); blad(lambda: g.dos(0x4C00)); blad(lambda: g.intr(0x21, ax=0x0100))
    sprawdz("===" in g.run("cls\nset Q====\nset")["output"], "kilka wierszy")
def klawisze(v, g):
    for raw in (False, True):
        g.keys("cls<ENTER>", raw); time.sleep(0.5); g.keys("echo Ab-1!@ (x) {y} \\/;:'\" zZ_+=~?", raw); g.keys("<LEFT><LEFT><DEL>Q<END>.<ENTER>", raw); time.sleep(0.5)
        sprawdz("\nAb-1!@ (x) {y} \\/;:'\" zZ_+=Q?." in g.screen(), (raw, g.screen()))
    g.keys("echo " + "0123456789" * 6 + "<ENTER>"); time.sleep(0.5); sprawdz("\n" + "0123456789" * 6 in g.screen(), "dlugi tekst")
    g.keys("pause<ENTER>"); time.sleep(0.5); g.keys("<CTRL-C>"); time.sleep(0.5); sprawdz(g.at_prompt(), "po Ctrl-C")
def rownolegle(v, g):
    """HTGET i FTP na tym samym sterowniku, gdy agent pracuje bez przerwy."""
    port = emu.serve(); g.connect(); n = 0
    for _ in range(3):
        g.delete("R:\\F.BIN"); g.keys(f"htget -o R:\\F.BIN http://10.0.2.2:{port}/f.bin<ENTER>"); time.sleep(0.2); end = time.time() + 40
        while time.time() < end:
            g.screen(); g.stat(); g.write("R:\\X.BIN", DANE[:3000]); sprawdz(g.read("R:\\X.BIN") == DANE[:3000], "plik agenta"); n += 1
            if g.at_prompt(): break
        sprawdz(g.read("R:\\F.BIN") == emu.PAYLOAD, "plik z HTGET sie rozni")
    sprawdz(n > 3, f"za malo operacji w trakcie: {n}")
def ftp(v, g):
    stop = []; err = []
    def w_tle():
        try:
            while not stop: g.screen(); g.stat(); g.listdir("R:\\*.*")
        except Exception as e: err.append(e)
    g.connect(); t = threading.Thread(target=w_tle); t.start()
    try: r = edge.ftp(v)
    finally: stop.append(1); t.join()
    sprawdz(not err, err); sprawdz(r, v.screen())
def grafika(v, g):
    g.write("R:\\GFX.COM", open(B + "GFX.COM", "rb").read())
    for t in "axce46":
        g.keys(f"R:\\GFX {t}<ENTER>"); time.sleep(3 if t != "c" else 4); sprawdz(g.text() is None, t); p, opis = g.screenshot(); w, h, a = odczyt(p)
        f = v.img + ".ppm"; v.mon(f'screendump "{f}"'); time.sleep(0.7); b = open(f, "rb").read(); os.remove(f)
        _, wh, _, px = b.split(b"\n", 3); W, Hh = map(int, wh.split()); sx, sy = W // w, Hh // h
        sprawdz(sx >= 1 and sy >= 1 and len(set(a[i:i + 3] for i in range(0, len(a), 3))) >= 2, (t, opis, W, Hh))
        zle = sum(any(abs(a[(y * w + x) * 3 + k] - px[(y * sy * W + x * sx) * 3 + k]) > 4 for k in range(3)) for y in range(h) for x in range(0, w))
        sprawdz(zle == 0, f"tryb {t} ({opis}): {zle} innych punktow niz w QEMU {W}x{Hh}")
        g.keys("<ENTER>"); time.sleep(0.5); sprawdz(g.at_prompt(), t)
def odczyt(p):
    w, h = struct.unpack(">II", p[16:24]); i = p.index(b"IDAT"); n = int.from_bytes(p[i - 4:i], "big"); d = zlib.decompress(p[i + 4:i + 4 + n]); k = w * 3 + 1
    return w, h, b"".join(d[y * k + 1:(y + 1) * k] for y in range(h))
def bezpieczenstwo(v, g):
    i = g.connect(); zly = puppet.Agent(g.host, g.port, bytes(16)); blad(lambda: zly.connect(1), puppet.Offline)
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(0.5); a = (g.host, g.port)
    def cisza(p):
        s.sendto(p, a)
        try: return s.recv(2000) and False
        except TimeoutError: return True
    k = puppet.pack(g.key, puppet.KEYS, i.session, 1000, struct.pack("<H", 0x1E61)); s.sendto(k, a); sprawdz(s.recv(2000), "klawisz"); s.sendto(k, a); sprawdz(s.recv(2000), "powtorka"); g.seq = 1001
    time.sleep(0.2); sprawdz(g.screen().endswith("\\>a"), "powtorzony pakiet wpisal klawisz drugi raz: " + g.screen()[-20:])
    sprawdz(cisza(k), "stary pakiet przyjety"); z = bytearray(puppet.pack(g.key, puppet.KEYS, i.session, 5000, b"b\x30")); z[-1] ^= 1; sprawdz(cisza(bytes(z)), "zmieniony pakiet przyjety")
    st = puppet.unpack(g.key, (s.sendto(puppet.pack(g.key, puppet.KEYS, i.session ^ 1, 9000, b"b\x30"), a), s.recv(2000))[1]); sprawdz(st[3] == puppet.SESSION, "stara sesja")
    for n in (0, 3, 20, 24, 500, 1400): s.sendto((b"PUP1" + random.randbytes(n))[:1400], a)
    sprawdz(g.screen().endswith("\\>a"), "ekran"); g.keys("<ESC>"); podstawy(v, g)
def siec(v, g):
    a = g.connect().session; r = g.run("siec", 60); sprawdz(r["done"] and g.info.session != a, r); podstawy(v, g)
    sprawdz("nowy adres" in g.run("puppet")["output"], "odswiezenie"); wolne = lambda: g.intr(0x21, ax=0x4800, bx=0xffff).bx
    w = wolne(); v.type("puppet /u\n"); time.sleep(1); g.info = None; blad(lambda: g.connect(1), puppet.Offline)
    v.type("puppet\n"); time.sleep(1.5); podstawy(v, g); sprawdz(abs(wolne() - w) < 16, "wyciek pamieci")
def zawieszony(v, g):
    g.write("R:\\GFX.COM", open(B + "GFX.COM", "rb").read()); g.keys("R:\\GFX z<ENTER>"); time.sleep(1); sprawdz(g.program()[0] == "GFX", g.program()); sprawdz("GFX z" in g.screen(), "ekran"); blad(lambda: g.run("dir"))
    sprawdz(g.size("A:\\KERNEL.SYS") == 46485, "DOS w tle petli"); sprawdz(g.reboot(wait=60), "restart"); time.sleep(2); podstawy(v, g)
def czeka(v, g):
    """Programy czekajace na klawisz: DOS zajety (PAUSE), BIOS (MORE), polecenie ponad limit."""
    r = g.run("pause", 2); sprawdz(not r["done"] and "~P" in r["screen"], r); g.write("R:\\W.TXT", b"abc"); sprawdz(g.read("R:\\W.TXT") == b"abc", "plik w czasie PAUSE")
    g.keys("<ENTER>"); time.sleep(0.5); sprawdz(g.at_prompt(), "prompt"); g.keys("ftp 10.0.2.2<ENTER>"); time.sleep(1); g.screen(); g.keys("<CTRL-C>"); time.sleep(1); g.keys("<ESC>")
def gubienie(v, g):
    """Co czwarty pakiet ginie, co dziesiaty przychodzi dwa razy."""
    R = random.Random(5); s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("127.0.0.1", 0)); o = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); cel = (g.host, g.port); kto = []
    def tam():
        while True:
            d, a = s.recvfrom(2000); kto[:] = [a]
            for _ in range(0 if R.random() < .25 else 2 if R.random() < .1 else 1): o.sendto(d, cel)
    def nazad():
        while True:
            try: d = o.recv(2000)
            except OSError: time.sleep(0.01); continue
            for _ in range(0 if R.random() < .25 else 2 if R.random() < .1 else 1): s.sendto(d, kto[0])
    o.bind(("127.0.0.1", 0)); [threading.Thread(target=f, daemon=True).start() for f in (tam, nazad)]
    z = puppet.Agent("127.0.0.1", s.getsockname()[1]); z.connect(10); z.write("R:\\G.BIN", DANE[:30000]); sprawdz(z.read("R:\\G.BIN") == DANE[:30000], "plik")
    for i in range(12): z.keys(chr(97 + i), False)
    time.sleep(0.3); sprawdz(z.screen().endswith("\\>abcdefghijkl"), z.screen()[-30:])
def kabel(v, g):
    """Kabel wprost, bez DHCP: agent pod stalym adresem odpowiada na ARP i na szukanie przez rozgloszenie."""
    sprawdz(v.wait("Staly adres: 169.254.1.200", "169.254.1.200, port UDP 19930", "A:\\>", t=70), "start")
    ja = bytes.fromhex("020000000001"); ip = socket.inet_aton("169.254.7.7"); on = socket.inet_aton("169.254.1.200"); s = v.kabel; s.settimeout(3)
    def ramka(f, dobra):
        s.sendto(f.ljust(60, b"\0"), ("127.0.0.1", v.pv))
        while True:
            r = s.recv(2000)
            if dobra(r): return r
    arp = ramka(b"\xff" * 6 + ja + bytes.fromhex("08060001080006040001") + ja + ip + bytes(6) + on, lambda r: r[12:14] == b"\x08\x06" and r[20:22] == b"\0\2"); sprawdz(arp[:6] == ja and arp[28:32] == on and arp[38:42] == ip and arp[22:28] == arp[6:12], arp.hex())
    for cel_mac, cel in ((b"\xff" * 6, socket.inet_aton("169.254.255.255")), (arp[6:12], on)):
        d = puppet.pack(g.key, puppet.HELLO, 0, 0, b"12345678"); u = struct.pack(">HHHH", 5555, puppet.PORT, 8 + len(d), 0) + d
        h = struct.pack(">BBHHHBBH4s4s", 0x45, 0, 20 + len(u), 1, 0, 64, 17, 0, ip, cel); h = h[:10] + edge.csum(h) + h[12:]
        r = ramka(cel_mac + ja + b"\x08\0" + h + u, lambda r: r[23:24] == b"\x11" and r[36:38] == struct.pack(">H", 5555)); n = puppet.unpack(g.key, r[42:])
        sprawdz(r[:6] == ja and r[26:30] == on and r[30:34] == ip and edge.csum(r[14:34]) == b"\0\0" and n and n[4][:8] == b"12345678" and puppet.Info(n[4][8:]).ip == "169.254.1.200", r.hex())
def szukaj(v, g):
    stare = puppet._interfaces; puppet._interfaces = lambda: [("lo0", "127.0.0.1", "127.0.0.1")]
    try: f = puppet.discover(g.key, 1.5, g.port); sprawdz(list(f) == ["127.0.0.1"] and f["127.0.0.1"].ip == "10.0.2.15", f); sprawdz(puppet.discover(bytes(16), 0.8, g.port) == {}, "zly klucz")
    finally: puppet._interfaces = stare
def bezklucza(v, g):
    """Obraz z wydania: siec dziala, a agent sie nie wlacza, dopoki nikt nie wpisze klucza."""
    sprawdz(v.wait("Siec dziala", "Brak klucza", "A:\\>", t=60), "start")
    for k in (bytes(16), g.key): blad(lambda: puppet.Agent(g.host, g.port, k).connect(1), puppet.Offline)
    sprawdz(edge.ping(v, "10.0.2.2"), "ping")
def mcp(v, g):
    """Caly serwer MCP jako osobny proces, tak jak uruchamia go Claude."""
    p = subprocess.Popen([sys.executable, floppy.ROOT + "/remote/mcp_server.py"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env=dict(os.environ, PUPPET_HOST=g.host, PUPPET_PORT=str(g.port))); n = 0
    def rpc(m, **k):
        nonlocal n; n += 1; p.stdin.write(json.dumps(dict(jsonrpc="2.0", id=n, method=m, params=k)) + "\n"); p.stdin.flush(); r = json.loads(p.stdout.readline()); sprawdz(r["id"] == n, r); return r.get("result") or r
    def t(name, zle=False, **a): r = rpc("tools/call", name=name, arguments=a); sprawdz(r.get("isError") == zle, r); return "\n".join(c.get("text", c["type"]) for c in r["content"])
    def ma(x, *w): sprawdz(all(i in x for i in w), x)
    try:
        sprawdz(rpc("initialize", protocolVersion="2025-06-18", capabilities={}, clientInfo={})["serverInfo"]["name"] == "puppet", "init"); p.stdin.write('{"jsonrpc":"2.0","method":"notifications/initialized"}\n'); sprawdz(len(rpc("tools/list")["tools"]) == 11, "lista")
        ma(t("pc_info"), "MAC ", "czeka na polecenie", "R:"); ma(t("pc_screen"), "Siec dziala", "kursor"); ma(t("pc_run", command="ver"), "Kod wyjscia: 0", "FreeCom"); ma(t("pc_list", path="A:/NET"), "PUPPET.COM")
        t("pc_write_file", path="R:\\A.TXT", text="Zażółć\nabc"); ma(t("pc_read_file", path="R:\\A.TXT"), "abc"); ma(t("pc_read_file", path="A:\\NET\\PUPPET.COM"), "Plik binarny", "PKT DRVR"); ma(t("pc_read_file", True, path="R:\\NIC"), "nie ma takiego pliku")
        f = v.img + ".bin"; open(f, "wb").write(DANE); t("pc_upload", local_path=f, path="R:\\D.BIN"); ma(t("pc_download", True, path="R:\\D.BIN", local_path=f), "istnieje"); os.remove(f); t("pc_download", path="R:\\D.BIN", local_path=f); sprawdz(open(f, "rb").read() == DANE, "plik"); os.remove(f)
        t("pc_upload", local_path=B + "GFX.COM", path="R:\\GFX.COM"); ma(t("pc_keys", text="r:\\gfx a<ENTER>", wait=3), "320x200", "image"); ma(t("pc_run", True, command="dir"), "nie czeka na polecenie"); t("pc_keys", text=" "); ma(t("pc_wait"), "czeka na polecenie")
        ma(t("pc_run", command="pause", timeout=1), "jeszcze trwa"); t("pc_keys", text=" "); ma(t("pc_reboot", timeout=60), "wstal"); ma(t("pc_wait", text="RAM) albo", timeout=20), "Jest."); ma(t("pc_info"), "czeka na polecenie"); t("pc_keys", True); sprawdz("error" in rpc("bzdura"), "blad")
    finally: p.stdin.close(); p.wait(5)
KARTY = "rtl8139 ne2k_pci pcnet tulip i82559c e1000 +e1000-82544gc e1000-82543gc ne2k_isa,irq=9,iobase=0x300 3c590 3c595 3c515 epro10p".split()
CASES = [f"podstawy:{k}" for k in KARTY] + [f"rownolegle:{k}" for k in ("rtl8139", "ne2k_pci", "pcnet", "i82559c", "3c595", "e1000", "epro10p", "tulip")] + \
    [f"{n}:rtl8139" for n in ("klawisze", "ftp", "grafika", "bezpieczenstwo", "siec", "zawieszony", "czeka", "gubienie", "mcp", "szukaj")] + ["gubienie:3c590", "ftp:ne2k_pci", "zawieszony:3c595", "siec:e1000", "bezklucza:rtl8139", "mcp:3c595", "kabel:rtl8139", "kabel:3c590", "kabel:pcnet"]
def run(c):
    n, _, k = c.partition(":"); k = k or "rtl8139"; t = time.time(); p = edge.freeport(); net = edge.NET(k.lstrip("+"), f",hostfwd=udp:127.0.0.1:{p}-:19930")
    if n == "kabel":
        o = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); o.bind(("127.0.0.1", 0)); net = (*edge.cable(p, o.getsockname()[1]), "-device", k + ",netdev=n")
    v = edge.VM("z-" + "".join(x if x.isalnum() else "_" for x in c), *net, obraz="boot-into-puppet.img" if n == "bezklucza" else "puppet.img")
    try:
        if n == "kabel": v.kabel, v.pv = o, p
        elif n != "bezklucza": sprawdz(v.wait("Siec dziala", "A:\\>", t=60), "start")
        globals()[n](v, puppet.Agent("127.0.0.1", p)); return c, None, time.time() - t, ""
    except Exception as e: return c, "".join(traceback.format_exception(e, limit=-3))[-900:], time.time() - t, v.screen()[-900:]
    finally: v.close()
if __name__ == "__main__":
    with ThreadPoolExecutor(int(os.environ.get("WORKERS", 9))) as ex: R = list(ex.map(run, sys.argv[1:] or CASES))
    for c, e, t, _ in R: print(f"{c:42}{'BLAD' if e else 'OK'}  {t:.0f}s")
    for c, e, _, s in R:
        if e: print(f"##### {c}\n{e}\n--- ekran\n{s}")
    sys.exit(any(r[1] for r in R))
