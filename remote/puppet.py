"""Klient zdalnego sterowania komputerem z DOS-em (agent PUPPET.COM). Tylko biblioteka standardowa.
Protokol: PROTOKOL.md obok. Z wiersza polecen: python3 remote/puppet.py --help"""
import os, re, secrets, socket, struct, subprocess, sys, time, zlib
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PORT, CP = 19930, "cp437"
HELLO, PEEK, POKE, PORT_IO, KEYS, SCAN, STAT, INDEX, BOOT, CANCEL, INTR = range(11)
OK, PENDING, BUSY, BAD, SESSION = range(5)

class Error(Exception): pass
class Offline(Error): pass

# ---------------------------------------------------------------- podpis Chaskey-12
def _rot(x, n): return (x << n | x >> 32 - n) & 0xffffffff
def _perm(a, b, c, d, rounds=12):
    for _ in range(rounds):
        a = a + b & 0xffffffff; b = _rot(b, 5) ^ a; a = _rot(a, 16)
        c = c + d & 0xffffffff; d = _rot(d, 8) ^ c
        a = a + d & 0xffffffff; d = _rot(d, 13) ^ a
        c = c + b & 0xffffffff; b = _rot(b, 7) ^ c; c = _rot(c, 16)
    return a, b, c, d
def _dbl(k):
    n = int.from_bytes(struct.pack("<4I", *k), "little") << 1
    if n >> 128: n = n & (1 << 128) - 1 ^ 0x87
    return struct.unpack("<4I", n.to_bytes(16, "little"))
def chaskey(key, msg, rounds=12):
    k = struct.unpack("<4I", key); k1 = _dbl(k); v = k
    full = len(msg) > 0 and len(msg) % 16 == 0
    sub = k1 if full else _dbl(k1)
    if not full: msg += b"\1" + bytes(-(len(msg) + 1) % 16)
    w = struct.unpack(f"<{len(msg) // 4}I", msg)
    for i in range(0, len(w) - 4, 4): v = _perm(*(x ^ y for x, y in zip(v, w[i:i + 4])), rounds)
    v = _perm(*(x ^ y ^ z for x, y, z in zip(v, w[-4:], sub)), rounds)
    return struct.pack("<4I", *(x ^ y for x, y in zip(v, sub)))

# ---------------------------------------------------------------- transport
def load_key(path=None):
    path = path or os.environ.get("PUPPET_KEY", ROOT + "/klucz.txt")
    try: return bytes.fromhex(open(path).read().split()[0])
    except FileNotFoundError: raise Error(f"Brak klucza {path}. Tworzy go polecenie make przy budowaniu dyskietki.")
NOKEY = b"TU-WPISZ-32-CYFRY-SZESNASTKOWE--"
def set_key(img, path=None):
    """Wpisuje klucz do obrazu dyskietki z wydania; gdy klucza jeszcze nie ma, tworzy go. Zwraca sciezke klucza."""
    path = path or os.environ.get("PUPPET_KEY", ROOT + "/klucz.txt"); d = open(img, "rb").read()
    if d.count(NOKEY) != 1: raise Error(f"{img}: to nie jest obraz bez klucza (moze klucz jest juz wpisany).")
    if not os.path.exists(path):
        with open(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w") as f: f.write(secrets.token_hex(16) + "\n")
    with open(img, "r+b") as f: f.seek(d.index(NOKEY)); f.write(load_key(path).hex().encode())
    return path
def pack(key, op, session, seq, data=b"", status=0):
    body = struct.pack("<IIBBH", session, seq, op, status, len(data)) + data
    return b"PUP1" + chaskey(key, body)[:8] + body
def unpack(key, pkt):
    if len(pkt) < 24 or pkt[:4] != b"PUP1": return None
    ses, seq, op, st, n = struct.unpack_from("<IIBBH", pkt, 12)
    if len(pkt) < 24 + n or chaskey(key, pkt[12:24 + n])[:8] != pkt[4:12]: return None
    return ses, seq, op, st, pkt[24:24 + n]
def _interfaces():
    """Interfejsy z adresem IPv4: [(nazwa, adres, rozgloszeniowy)]"""
    out, cur = [], None
    try: txt = subprocess.run(["ifconfig"], capture_output=True, text=True, timeout=5).stdout
    except (OSError, subprocess.SubprocessError): return []
    for l in txt.splitlines():
        if m := re.match(r"(\S+?):? ", l): cur = m[1]
        elif m := re.search(r"inet (\d[\d.]+) .*broadcast (\d[\d.]+)", l): out.append((cur, m[1], m[2]))
    return out
def discover(key, wait=1.5, port=PORT):
    """Szuka agentow w sieci lokalnej: {adres: info}. Odpowiadaja tylko te z naszym kluczem."""
    chal, found, socks = os.urandom(8), {}, []
    pkt = pack(key, HELLO, 0, 0, chal)
    for _, ip, bc in _interfaces():
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        try: s.bind((ip, 0)); s.setblocking(False); socks.append((s, bc))
        except OSError: s.close()
    end = time.time() + wait; nxt = 0
    while time.time() < end:
        if time.time() >= nxt:
            for s, bc in socks:
                try: s.sendto(pkt, (bc, port))
                except OSError: pass
            nxt = time.time() + 0.4
        for s, _ in socks:
            try: d, a = s.recvfrom(2000)
            except OSError: continue
            r = unpack(key, d)
            if r and r[2] == HELLO | 0x80 and r[4][:8] == chal: found[a[0]] = Info(r[4][8:])
        time.sleep(0.02)
    for s, _ in socks: s.close()
    return found

class Info:
    def __init__(s, b):
        (s.session, s.lastseq, s.ver, s.irq, mac, ip, s.seg, s.xoff, s.dta, s.xmax, s.indos) = struct.unpack_from("<IIBB6s4sHHHHI", b)
        s.mac, s.ip = mac.hex(":"), socket.inet_ntoa(ip); s.tmp = b[32:].split(b"\0")[0].decode(CP) or "A:"

class Regs(dict):
    @property
    def cf(s): return bool(s["flags"] & 1)
    __getattr__ = dict.__getitem__

class Agent:
    def __init__(s, host=None, port=None, key=None):
        s.key = key or load_key()
        s.port = port or int(os.environ.get("PUPPET_PORT", PORT)); s.host = host or os.environ.get("PUPPET_HOST"); s.info = None; s.seq = 0
        s.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    def connect(s, timeout=3):
        """Nawiazuje sesje. Bez podanego adresu szuka agenta w sieci."""
        if not s.host:
            f = discover(s.key, port=s.port)
            if not f: raise Offline("Nie znalazlem komputera z agentem w sieci lokalnej. Sprawdz, czy na jego ekranie jest „Zdalne sterowanie wlaczone”, albo podaj adres IP.")
            if len(f) > 1: raise Error("Odpowiada kilka komputerow: " + ", ".join(f) + ". Podaj adres IP.")
            s.host = next(iter(f))
        chal = os.urandom(8); pkt = pack(s.key, HELLO, 0, 0, chal); end = time.time() + timeout
        while time.time() < end:
            r = s._xchg(pkt, 0.4, lambda r: r[2] == HELLO | 0x80 and r[4][:8] == chal)
            if r: s.info = Info(r[4][8:]); s.seq = s.info.lastseq; return s.info
        raise Offline(f"{s.host} nie odpowiada na porcie UDP {s.port}.")
    def _xchg(s, pkt, t, want):
        try: s.sock.sendto(pkt, (s.host, s.port))
        except OSError as e: time.sleep(t); return None
        end = time.time() + t
        while (left := end - time.time()) > 0:
            s.sock.settimeout(left)
            try: d, _ = s.sock.recvfrom(2000)
            except TimeoutError: return None
            except OSError: time.sleep(min(0.05, left)); continue
            r = unpack(s.key, d)
            if r and want(r): return r
    def call(s, op, data=b"", timeout=8):
        """Jedna operacja. Numer kolejny sprawia, ze powtorzony pakiet nie wykona jej drugi raz."""
        if not s.info: s.connect()
        end = time.time() + timeout; seen = time.time(); rto = 0.15; again = False
        s.seq += 1; pkt = pack(s.key, op, s.info.session, s.seq, data); seq = s.seq
        while time.time() < end:
            r = s._xchg(pkt, rto, lambda r: r[2] == op | 0x80 and r[1] == seq)
            if r:
                seen = time.time()
                if r[3] == OK: return r[4]
                if r[3] == BAD: raise Error("Agent odrzucil operacje.")
                if r[3] == SESSION and not again:       # komputer wstal od nowa
                    again = True; s.connect(); s.seq += 1; seq = s.seq; pkt = pack(s.key, op, s.info.session, seq, data); continue
                if r[3] == BUSY: s.cancel(); s.seq += 1; seq = s.seq; pkt = pack(s.key, op, s.info.session, seq, data)
                time.sleep(0.03)
            else: rto = min(rto * 1.5, 0.4)
            if time.time() - seen > 4: break
        if time.time() - seen > 3: s.info = None; raise Offline(f"{s.host} przestal odpowiadac.")
        s.cancel(); raise Error("Komputer jest zajety: program nie dopuszcza teraz operacji na plikach ani wywolan DOS-u. Odczyt ekranu i klawisze nadal dzialaja.")
    def cancel(s):
        s.seq += 1; seq = s.seq
        for _ in range(4):
            r = s._xchg(pack(s.key, CANCEL, s.info.session, seq), 0.3, lambda r: r[2] == CANCEL | 0x80 and r[1] == seq)
            if r: return r[4][0] == 1

    # ------------------------------------------------------------ pamiec i porty
    def peek(s, seg, off, n, step=1, plane=255):
        out = b""; m = 1024
        while len(out) < n:
            k = min(m, n - len(out)); out += s.call(PEEK, struct.pack("<HHHBB", seg, off + len(out) * step & 0xffff, k, step, plane))
        return out
    def poke(s, seg, off, data):
        for i in range(0, len(data), 1024): s.call(POKE, struct.pack("<HH", seg, off + i) + data[i:i + 1024])
    def inp(s, port, size=1): return int.from_bytes(s.call(PORT_IO, struct.pack("<BHI", size, port, 0)), "little")
    def outp(s, port, val, size=1): s.call(PORT_IO, struct.pack("<BHI", size | 0x80, port, val))
    def index(s, port, first, n): return s.call(INDEX, struct.pack("<HBB", port, first, n))
    def intr(s, no, data=b"", out=None, timeout=8, **r):
        """Wywolanie przerwania. Rejestr = 'buf' wskazuje na data. out=(seg, off, ile); seg=None: bufor."""
        if not s.info: s.connect()
        v = lambda n: s.info.xoff if r.get(n) == "buf" else r.get(n, 0xffff if n in ("ds", "es") else 0) & 0xffff
        seg, off, n = out or (None, None, 0); seg = 0xffff if seg is None else seg; off = s.info.xoff if off is None else off
        regs = [v(x) for x in ("ax", "bx", "cx", "dx", "si", "di", "bp", "ds", "es")]
        b = s.call(INTR, struct.pack("<BBHHH9H", no, 0, seg, off, n, *regs) + data, timeout)
        R = Regs(zip(("flags", "ax", "bx", "cx", "dx", "si", "di", "bp", "ds", "es"), struct.unpack_from("<10H", b))); R["data"] = b[26:]
        return R
    def dos(s, ax, data=b"", out=None, **r):
        x = s.intr(0x21, data, out, ax=ax, **r)
        if x.cf: raise DosError(x.ax)
        return x

    # ------------------------------------------------------------ stan i ekran
    def stat(s):
        c, t, indos, crit, in13, dst, psp, dseq = struct.unpack("<IIBBBBHI", s.call(STAT))
        return dict(idle=c, ticks=t, indos=indos, crit=crit, psp=psp)
    def program(s, psp=None):
        """(nazwa uruchomionego programu, czy to powloka)"""
        psp = psp or s.stat()["psp"]
        parent = struct.unpack("<H", s.peek(psp, 0x16, 2))[0]
        return s.peek(psp - 1, 8, 8).split(b"\0")[0].decode(CP), parent == psp
    def at_prompt(s):
        a = s.stat()
        if not s.program(a["psp"])[1]: return False
        time.sleep(0.06); b = s.stat()
        return a["psp"] == b["psp"] and b["idle"] > a["idle"]
    def video(s):
        b = s.peek(0x40, 0x49, 30); rows = s.peek(0x40, 0x84, 3)
        return dict(mode=b[0] & 0x7f, cols=b[1] | b[2] << 8, start=b[5] | b[6] << 8, page=b[25], cur=(b[7 + 2 * (b[25] & 7)], b[8 + 2 * (b[25] & 7)]),
            shape=b[23] | b[24] << 8, rows=rows[0] + 1 if 20 <= rows[0] < 100 else 25, height=rows[1] | rows[2] << 8)
    def text(s):
        """Ekran tekstowy jako lista wierszy albo None w trybie graficznym."""
        v = s.video()
        if v["mode"] not in (0, 1, 2, 3, 7) and not (v["mode"] > 0x13 and s._vga_text()): return None
        b = s.peek(0xb000 if v["mode"] == 7 else 0xb800, v["start"], v["cols"] * v["rows"], 2)
        return ["".join(map(_glyph, b[i:i + v["cols"]])).rstrip() for i in range(0, len(b), v["cols"])], v
    def _vga_text(s): return not s.index(0x3ce, 6, 1)[0] & 1

    # ------------------------------------------------------------ klawiatura
    def keys(s, text, raw=False, delay=0.0):
        """Wpisuje tekst. Klawisze specjalne w <>: <ENTER> <ESC> <F1> <UP> <CTRL-C> <ALT-X> <LT> (znak <)."""
        seq = parse_keys(text)
        if raw:
            for up, codes in seq: s.call(SCAN, bytes(c for c in codes)); time.sleep(delay or 0.03)
            return
        words = [w for w, _ in seq]; end = time.time() + 20
        if None in words: raise Error("Tego klawisza nie da sie podac przez bufor BIOS-u, uzyj trybu raw.")
        while words:
            w = words[:1 if delay else 12]; n = struct.unpack("<I", s.call(KEYS, struct.pack(f"<{len(w)}H", *w)))[0]
            words = words[n:]
            if words:
                if time.time() > end: raise Error(f"Program nie odbiera klawiszy (zostalo {len(words)}).")
                time.sleep(delay if n and delay else 0.05)

    # ------------------------------------------------------------ pliki
    def _path(s, p): return p.replace("/", "\\").encode(CP) + b"\0"
    def read(s, path, limit=None, progress=None):
        h = s.dos(0x3D00, s._path(path), dx="buf").ax; out = bytearray()
        try:
            while limit is None or len(out) < limit:
                r = s.dos(0x3F00, bx=h, cx=1024, dx="buf", out=(None, None, 1024))
                out += r.data[:r.ax]
                if progress: progress(len(out))
                if r.ax < 1024: break
        finally: s.dos(0x3E00, bx=h)
        return bytes(out if limit is None else out[:limit])
    def write(s, path, data, progress=None):
        h = s.dos(0x3C00, s._path(path), cx=0, dx="buf").ax
        try:
            for i in range(0, len(data), 1024):
                c = data[i:i + 1024]; n = s.dos(0x4000, c, bx=h, cx=len(c), dx="buf").ax
                if n != len(c): raise Error(f"Brak miejsca na dysku, zapisano {i + n} z {len(data)} bajtow.")
                if progress: progress(i + n)
        finally: s.dos(0x3E00, bx=h)
    def delete(s, path):
        try: s.dos(0x4100, s._path(path), dx="buf")
        except DosError as e:
            if e.code not in (2, 3): raise
    def size(s, path):
        """Rozmiar pliku albo None."""
        for e in s.listdir(path): return e["size"]
    def listdir(s, pattern):
        """Wpisy pasujace do wzorca, np. C:\\\\*.*"""
        if not s.info: s.connect()
        s.dos(0x1A00, ds=s.info.seg, dx=s.info.dta); out = []
        try:
            r = s.dos(0x4E00, s._path(pattern), cx=0x37, dx="buf", out=(s.info.seg, s.info.dta, 43))
            while True:
                at, tm, dt, sz, nm = struct.unpack("<BHHI13s", r.data[21:43])
                out.append(dict(name=nm.split(b"\0")[0].decode(CP), size=sz, dir=bool(at & 16), attr=at,
                    time=f"{(dt >> 9) + 1980}-{dt >> 5 & 15:02}-{dt & 31:02} {tm >> 11:02}:{tm >> 5 & 63:02}"))
                r = s.dos(0x4F00, out=(s.info.seg, s.info.dta, 43))
        except DosError as e:
            if e.code not in (2, 18): raise
        return [e for e in out if e["name"] not in (".", "..")]

    # ------------------------------------------------------------ polecenia
    def run(s, command, timeout=30, limit=200000):
        """Uruchamia polecenie z wiersza DOS-u i zwraca dict(done, errorlevel, output, screen)."""
        if not s.at_prompt(): raise Error(f"Komputer nie czeka na polecenie (dziala: {s.program()[0] or 'powloka'}). Obejrzyj ekran; program mozna zamknac klawiszami albo zrestartowac komputer.")
        t = s.info.tmp + "\\~P"; lines = ["@echo off"]
        for l in command.splitlines():
            if not l.strip(): continue
            first = l.split()[0].lower().rsplit("\\", 1)[-1]
            c = ("call " if first.endswith(".bat") or "." not in first and first not in INTERNAL else "") + l
            lines.append(c if ">" in l else f"{c} >>{t}.OUT")
        lines += [f"echo %ERRORLEVEL%>{t}.END", ""]
        for e in (".OUT", ".END"): s.delete(t + e)
        s.write(t + ".BAT", "\r\n".join(lines).encode(CP, "replace"))
        s.keys("<ESC>" + t.replace("<", "<LT>") + "<ENTER>")
        end = time.time() + timeout; pause = 0.05
        while time.time() < end:
            time.sleep(pause); pause = min(pause * 1.4, 0.5)
            try:
                if s.size(t + ".END"): break
            except Offline:                         # np. SIEC laduje sterownik od nowa
                time.sleep(1)
            except DosError: pass
            except Error: pass
        else: return dict(done=False, errorlevel=None, output="", screen=s.screen())
        lvl = s.read(t + ".END").decode(CP).strip(); out = b""
        if s.size(t + ".OUT"): out = s.read(t + ".OUT", limit)
        return dict(done=True, errorlevel=int(lvl) if lvl.isdigit() else None, output=out.decode(CP).replace("\r\n", "\n"), screen=s.screen())
    def screen(s):
        t = s.text()
        return "\n".join(t[0]).rstrip() if t else f"[tryb graficzny {s.video()['mode']:02X}h]"
    def reboot(s, cold=False, wait=0):
        """Restart. wait>0: czeka tyle sekund, az agent wstanie w nowej sesji."""
        if not s.info: s.connect()
        old = s.info.session
        try: s.call(BOOT, bytes([cold, 0]), 2)
        except Error: pass
        end = time.time() + wait; s.info = None
        while time.time() < end:
            try:
                if s.connect(2).session != old: return True
            except Error: pass
            time.sleep(0.5)
        return False

    # ------------------------------------------------------------ obraz grafiki
    def screenshot(s):
        """(PNG, opis) biezacego ekranu graficznego VGA/EGA/CGA."""
        v = s.video(); m = v["mode"]; w = v["cols"] * 8
        pal = s.intr(0x10, ax=0x1017, bx=0, cx=256, dx="buf", out=(None, None, 768)).data
        rgb = [bytes(min(255, c << 2 | c >> 4) for c in pal[i:i + 3]) for i in range(0, 768, 3)]
        if m in (0xd, 0xe, 0x10, 0x12, 0x11, 0xf):
            h = {0xd: 200, 0xe: 200, 0x10: 350, 0xf: 350}.get(m, 480); bpl = s.index(0x3d4, 0x13, 1)[0] * 2; c = s.index(0x3d4, 0xc, 2); st = c[0] << 8 | c[1]
            att = s.intr(0x10, ax=0x1009, dx="buf", out=(None, None, 17)).data
            pl = [s.peek(0xa000, st, bpl * h, 1, p) for p in range(4 if m != 0x11 else 1)]
            rows = []
            for y in range(h):
                row = bytearray()
                for x in range(w // 8):
                    b = [p[y * bpl + x] for p in pl]
                    for k in range(7, -1, -1): row += rgb[att[sum((q >> k & 1) << i for i, q in enumerate(b)) if m != 0x11 else 15 * (b[0] >> k & 1)]]
                rows.append(bytes(row))
        elif m == 0x13:
            seq4, c = s.index(0x3c4, 4, 1)[0], s.index(0x3d4, 0, 0x19); dbl = (c[9] & 0x1f) + 1 if not c[9] & 0x80 else 2
            vde = (c[0x12] | (c[7] & 2) << 7 | (c[7] & 0x40) << 3) + 1; h = vde // dbl; w = (c[1] + 1) * 4; bpl = c[0x13] * 8; st = c[0xc] << 8 | c[0xd]
            if seq4 & 8: px = s.peek(0xa000, st * 4 & 0xffff, min(bpl * h, 65536))
            else:                                   # tryb X: cztery plaszczyzny
                q = [s.peek(0xa000, st, bpl // 4 * h, 1, p) for p in range(4)]; px = bytes(x for t in zip(*q) for x in t)
            rows = [b"".join(rgb[x] for x in px[y * bpl:y * bpl + w].ljust(w, b"\0")) for y in range(h)]
        elif m in (4, 5, 6):
            b = s.peek(0xb800, 0, 16384); w = 640 if m == 6 else 320; h = 200; rows = []
            col = [b"\0\0\0", b"\x55\xff\xff", b"\xff\x55\xff", b"\xff\xff\xff"]
            for y in range(h):
                r = b[(y & 1) * 8192 + y // 2 * 80:][:80]
                rows.append(b"".join(col[x >> k & 3] for x in r for k in (6, 4, 2, 0)) if m != 6 else b"".join(b"\xff\xff\xff" if x >> k & 1 else b"\0\0\0" for x in r for k in range(7, -1, -1)))
        else: raise Error(f"Trybu graficznego {m:02X}h nie umiem jeszcze odczytac (obslugiwane: CGA, EGA, VGA, tryb X).")
        return png(rows), f"{len(rows[0]) // 3}x{len(rows)}, tryb {m:02X}h"

class DosError(Error):
    T = {2: "nie ma takiego pliku", 3: "nie ma takiego katalogu", 4: "za duzo otwartych plikow", 5: "odmowa dostepu (albo nosnik zabezpieczony)", 8: "brak pamieci",
        15: "nie ma takiego dysku", 18: "nie ma wiecej plikow", 19: "nosnik zabezpieczony przed zapisem", 21: "naped niegotowy", 80: "plik juz istnieje"}
    def __init__(s, code): s.code = code; super().__init__(f"Blad DOS-u {code}: {s.T.get(code, 'inny')}.")
INTERNAL = set("alias beep break cd chdir cls copy ctty date del dir echo erase exit fddebug goto history if lfnfor lh loadhigh loadfix md memory mkdir path pause popd prompt pushd rd rem ren rename rmdir set shift time truename type ver verify vol which for call ? a: b: c: d: e: f: r:".split())

def png(rows):
    c = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    return b"\x89PNG\r\n\x1a\n" + c(b"IHDR", struct.pack(">IIBBBBB", len(rows[0]) // 3, len(rows), 8, 2, 0, 0, 0)) + c(b"IDAT", zlib.compress(b"".join(b"\0" + r for r in rows))) + c(b"IEND", b"")
_LOW = " ☺☻♥♦♣♠•◘○◙♂♀♪♫☼►◄↕‼¶§▬↨↑↓→←∟↔▲▼"
def _glyph(b): return _LOW[b] if b < 32 else "⌂" if b == 127 else bytes([b]).decode(CP)

# ---------------------------------------------------------------- klawisze: znak -> (kod BIOS, kody klawiatury)
_ROWS = [(2, "1234567890-="), (16, "qwertyuiop[]"), (30, "asdfghjkl;'`"), (43, "\\zxcvbnm,./")]
_SHIFT = dict(zip('!@#$%^&*()_+{}:"~|<>?', "1234567890-=[];'`\\,./"))
_SC = {c: i + k for i, r in _ROWS for k, c in enumerate(r)} | {" ": 57}
_EXT = dict(UP=72, DOWN=80, LEFT=75, RIGHT=77, HOME=71, END=79, PGUP=73, PGDN=81, INS=82, DEL=83)
_NAMED = dict(ENTER=(28, 13), ESC=(1, 27), TAB=(15, 9), BS=(14, 8), SPACE=(57, 32))
def _press(sc, mods=(), ext=False):
    m = {"CTRL": 29, "ALT": 56, "SHIFT": 42}; e = [0xE0] if ext else []
    return [m[x] for x in mods] + e + [sc] + e + [sc | 128] + [m[x] | 128 for x in reversed(mods)]
def parse_keys(text):
    out = []
    for tok in re.findall(r"<[A-Za-z0-9-]+>|[\s\S]", text):
        if len(tok) == 1 or tok == "<>":
            if tok in "\r\n": out.append((0x1C0D, _press(28))); continue
            if tok == "\t": out.append((0x0F09, _press(15))); continue
            low = _SHIFT.get(tok, tok.lower()); sc = _SC.get(low, 0); sh = ("SHIFT",) if tok in _SHIFT or tok.isupper() else ()
            b = tok.encode(CP, "replace")[0]; out.append((sc << 8 | b, _press(sc, sh))); continue
        *mods, k = tok[1:-1].upper().split("-"); mods = tuple(mods)
        if any(x not in ("CTRL", "ALT", "SHIFT") for x in mods): raise Error(f"Nieznany klawisz {tok}")
        if k in ("LT", "GT"): ch, c = ("<", ",") if k == "LT" else (">", "."); out.append((_SC[c] << 8 | ord(ch), _press(_SC[c], ("SHIFT",)))); continue
        if k in _NAMED:
            sc, ch = _NAMED[k]
            if mods == ("SHIFT",) and k == "TAB": w = 0x0F00
            elif mods == ("CTRL",) and k == "ENTER": w = 0x1C0A
            elif mods == ("ALT",): w = sc << 8
            else: w = sc << 8 | ch
            out.append((w, _press(sc, mods)))
        elif k in _EXT:
            sc = _EXT[k]; ctl = dict(LEFT=0x73, RIGHT=0x74, END=0x75, PGDN=0x76, HOME=0x77, PGUP=0x84, UP=0x8D, DOWN=0x91, INS=0x92, DEL=0x93)
            w = {(): sc << 8 | 0xE0, ("CTRL",): ctl[k] << 8 | 0xE0, ("ALT",): sc + 0x50 << 8}.get(mods, sc << 8 | 0xE0)
            out.append((w & 0xFF00 if w & 0xFF == 0xE0 else w, _press(sc, mods, True)))
        elif re.fullmatch(r"F([1-9]|1[0-2])", k):
            n = int(k[1:]); sc = 58 + n if n < 11 else 76 + n
            w = {(): 58 + n if n < 11 else 122 + n, ("SHIFT",): 83 + n if n < 11 else 124 + n, ("CTRL",): 93 + n if n < 11 else 126 + n, ("ALT",): 103 + n if n < 11 else 128 + n}.get(mods)
            out.append((w << 8 if w else None, _press(sc, mods)))
        elif len(k) == 1 and mods and k.lower() in _SC:
            sc = _SC[k.lower()]; w = None
            if mods == ("CTRL",) and k.isalpha(): w = sc << 8 | ord(k) - 64
            elif mods == ("ALT",): w = (sc << 8 if k.isalpha() else 0x7600 + sc * 256 if k.isdigit() else None)
            elif mods == ("SHIFT",): w = sc << 8 | ord(k)
            out.append((w, _press(sc, mods)))
        elif k in ("CTRL", "ALT", "SHIFT"): out.append((None, _press({"CTRL": 29, "ALT": 56, "SHIFT": 42}[k])))
        else: raise Error(f"Nieznany klawisz {tok}")
    return out

def main():
    import argparse
    p = argparse.ArgumentParser(description="Zdalne sterowanie komputerem z dyskietka PUPPET"); p.add_argument("--host", help="adres IP (domyslnie: szukaj w sieci)"); p.add_argument("--port", type=int)
    q = p.add_subparsers(dest="c", required=True)
    for n, h, *a in (("szukaj", "agenci w sieci lokalnej"), ("info", "co to za komputer"), ("ekran", "zawartosc ekranu"), ("zrzut", "ekran graficzny do pliku PNG", "plik"), ("klawisze", "np. 'dir<ENTER>'", "tekst"),
        ("run", "uruchom polecenie DOS", "polecenie"), ("dir", "lista plikow", "wzorzec"), ("pobierz", "plik z DOS-u na Maca", "zrodlo", "cel"), ("wyslij", "plik z Maca do DOS-u", "zrodlo", "cel"), ("restart", "restart komputera"), ("klucz", "wpisz klucz do pobranego obrazu dyskietki", "obraz")):
        x = q.add_parser(n, help=h); [x.add_argument(i) for i in a]
    a = p.parse_args()
    try:
        if a.c == "klucz": print(f"Klucz z {set_key(a.obraz)} jest w obrazie {a.obraz}."); return
        if a.c == "szukaj":
            f = discover(load_key()); print("\n".join(f"{ip}  {i.mac}" for ip, i in f.items()) or "Nikt nie odpowiada."); return
        g = Agent(a.host, a.port); g.connect()
        if a.c == "info": print(f"{g.host}: MAC {g.info.mac}, IRQ karty {g.info.irq}, katalog roboczy {g.info.tmp}\\, dziala: {g.program()[0]}")
        elif a.c == "ekran": print(g.screen())
        elif a.c == "zrzut": b, d = g.screenshot(); open(a.plik, "wb").write(b); print(d)
        elif a.c == "klawisze": g.keys(a.tekst)
        elif a.c == "run": r = g.run(a.polecenie); print(r["output"] or r["screen"], end=""); sys.exit(0 if r["done"] else 2)
        elif a.c == "dir": [print(f"{e['name']:13}{'<DIR>' if e['dir'] else e['size']:>10}  {e['time']}") for e in g.listdir(a.wzorzec)]
        elif a.c == "pobierz": b = g.read(a.zrodlo); open(a.cel, "wb").write(b); print(len(b), "bajtow")
        elif a.c == "wyslij": b = open(a.zrodlo, "rb").read(); g.write(a.cel, b); print(len(b), "bajtow")
        elif a.c == "restart": print("wstal" if g.reboot(wait=90) else "nie odpowiada po restarcie")
    except (Error, OSError) as e: sys.exit(str(e))
if __name__ == "__main__": main()
