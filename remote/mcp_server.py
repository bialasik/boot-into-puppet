#!/usr/bin/env python3
"""Serwer MCP (stdio): daje Claude narzedzia do obslugi komputera z dyskietka PUPPET. Tylko biblioteka standardowa."""
import base64, json, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import puppet
from puppet import Error, Offline
AG = {}
def agent(a):
    h = a.get("host") or os.environ.get("PUPPET_HOST") or ""
    if h not in AG: AG[h] = puppet.Agent(h or None)
    return AG[h]
def T(t): return {"type": "text", "text": t}
def ekran(g):
    """Ekran jako tresc odpowiedzi: tekst albo obraz."""
    t = g.text()
    if t:
        rows, v = t; x, y = v["cur"]
        return [T("\n".join(rows).rstrip() + f"\n--- tryb {v['mode']:02X}h, {v['cols']}x{v['rows']}, kursor: wiersz {y + 1}, kolumna {x + 1}")]
    png, d = g.screenshot(); return [T(f"Ekran graficzny {d}"), {"type": "image", "data": base64.b64encode(png).decode(), "mimeType": "image/png"}]

def info(a):
    g = agent(a); i = g.connect(); mem = g.intr(0x12).ax; x = g.intr(0x21, ax=0x3000).ax; n, sh = g.program(); eq = g.peek(0, 0x475, 1)[0]
    dy = []
    for d in range(2, 26):
        r = g.intr(0x21, ax=0x3600, dx=d + 1)
        if r.ax != 0xffff: dy.append(f"{chr(65 + d)}: wolne {r.ax * r.bx * r.cx // 1024} KB z {r.ax * r.dx * r.cx // 1024} KB")
    st = "czeka na polecenie" if g.at_prompt() else f"dziala program {n}"
    return [T(f"Adres {g.host}, MAC {i.mac}, IRQ karty {i.irq if i.irq != 255 else 'nieznane'}\nDOS {x & 255}.{x >> 8:02}, pamiec podstawowa {mem} KB, dyski twarde wg BIOS: {eq}\nNapedy: {'; '.join(dy) or 'tylko dyskietki'}\n"
              f"Katalog roboczy (RAM-dysk, znika po restarcie): {i.tmp}\\\nStan: {st}")]
def screen(a): return ekran(agent(a))
def keys(a):
    g = agent(a); g.keys(a["text"], bool(a.get("raw"))); time.sleep(min(float(a.get("wait", 0.5)), 30)); return ekran(g)
def run(a):
    g = agent(a); r = g.run(a["command"], min(float(a.get("timeout", 30)), 600))
    if not r["done"]: return [T("Polecenie jeszcze trwa albo czeka na klawisz. Mozna uzyc pc_wait, pc_screen albo pc_keys."), *ekran(g)]
    o = r["output"].rstrip()
    return [T(f"Kod wyjscia: {r['errorlevel']}\n" + (o or "(program nic nie wypisal na standardowe wyjscie, ponizej ekran)"))] + ([] if o else ekran(g))
def wait(a):
    g = agent(a); end = time.time() + min(float(a.get("timeout", 30)), 600); txt = a.get("text")
    while time.time() < end:
        if txt and txt.lower() in g.screen().lower(): return [T("Jest."), *ekran(g)]
        if not txt and g.at_prompt(): return [T("Komputer czeka na polecenie."), *ekran(g)]
        time.sleep(0.4)
    return [T("Nie doczekalem sie."), *ekran(g)]
def ls(a):
    p = a["path"].replace("/", "\\"); p += "*.*" if p[-1:] in "\\:" else "" if "*" in p or "?" in p else "\\*.*"
    e = agent(a).listdir(p); return [T("\n".join(f"{x['name']:13}{'<DIR>' if x['dir'] else x['size']:>10}  {x['time']}" for x in e) or "(pusto albo nie ma takiego katalogu)")]
def read(a):
    b = agent(a).read(a["path"], min(int(a.get("limit", 20000)), 200000))
    if b"\0" in b[:4000]: return [T(f"Plik binarny, pierwsze {min(len(b), 512)} bajtow:\n" + "\n".join(f"{i:06x}  {b[i:i + 16].hex(' '):47}  " + "".join(chr(c) if 32 <= c < 127 else "." for c in b[i:i + 16]) for i in range(0, min(len(b), 512), 16)))]
    return [T(b.decode(puppet.CP).replace("\r\n", "\n").rstrip("\x1a"))]
def write(a):
    b = a["text"].replace("\r\n", "\n").replace("\n", "\r\n").encode(puppet.CP, "replace"); agent(a).write(a["path"], b); return [T(f"Zapisano {len(b)} bajtow w {a['path']}")]
def download(a):
    p = os.path.abspath(os.path.expanduser(a["local_path"]))
    if os.path.exists(p) and not a.get("overwrite"): raise Error(f"{p} juz istnieje. Zmien nazwe albo podaj overwrite=true.")
    b = agent(a).read(a["path"]); open(p, "wb").write(b); return [T(f"Pobrano {len(b)} bajtow do {p}")]
def upload(a):
    b = open(os.path.expanduser(a["local_path"]), "rb").read(); agent(a).write(a["path"], b); return [T(f"Wyslano {len(b)} bajtow do {a['path']}")]
def reboot(a):
    g = agent(a); ok = g.reboot(bool(a.get("cold")), min(float(a.get("timeout", 120)), 300))
    return [T("Komputer wstal i znow odpowiada." if ok else "Wyslano restart, ale komputer jeszcze nie odpowiada. Moze startuje z innego dysku albo nie ma w nim dyskietki.")]

S = lambda d: {"type": "string", "description": d}
N = lambda d: {"type": "number", "description": d}
F = lambda d: {"type": "boolean", "description": d}
RO, RW, DEL = {"readOnlyHint": True}, {"readOnlyHint": False, "destructiveHint": False}, {"readOnlyHint": False, "destructiveHint": True}
DOSP = "sciezka w DOS-ie, np. C:\\AUTOEXEC.BAT"
TOOLS = {  # nazwa: (funkcja, opis, parametry, wymagane, adnotacje)
    "pc_info": (info, "Informacje o starym komputerze z DOS-em: adres, pamiec, napedy i czy czeka na polecenie. Dobre na poczatek.", {}, [], RO),
    "pc_screen": (screen, "Biezacy ekran: tekst w trybie tekstowym, obraz PNG w trybie graficznym (CGA, EGA, VGA).", {}, [], RO),
    "pc_run": (run, "Uruchamia polecenie DOS-u i zwraca jego wynik oraz kod wyjscia. Kilka wierszy dziala jak plik wsadowy. Do programow, ktore cos wypisuja i koncza; programy pelnoekranowe uruchamiaj przez pc_keys.",
        {"command": S("polecenie, np. DIR C:\\ albo kilka wierszy"), "timeout": N("ile sekund czekac, domyslnie 30")}, ["command"], DEL),
    "pc_keys": (keys, "Wpisuje tekst i klawisze, potem zwraca ekran. Klawisze specjalne w nawiasach: <ENTER> <ESC> <TAB> <BS> <UP> <DOWN> <LEFT> <RIGHT> <HOME> <END> <PGUP> <PGDN> <INS> <DEL> <F1>..<F12> <CTRL-C> <ALT-X> <SHIFT-TAB>, a <LT> to znak mniejszosci.",
        {"text": S("np. edit c:\\config.sys<ENTER>"), "raw": F("wysylaj kody przez kontroler klawiatury; potrzebne grom i programom, ktore omijaja BIOS"), "wait": N("ile sekund odczekac przed odczytem ekranu, domyslnie 0.5")}, ["text"], DEL),
    "pc_wait": (wait, "Czeka, az na ekranie pojawi sie podany tekst, a bez tekstu: az komputer wroci do wiersza polecen.", {"text": S("szukany tekst, wielkosc liter bez znaczenia"), "timeout": N("sekundy, domyslnie 30")}, [], RO),
    "pc_list": (ls, "Lista plikow w katalogu DOS-u.", {"path": S("katalog albo wzorzec, np. C:\\ albo C:\\GRY\\*.EXE")}, ["path"], RO),
    "pc_read_file": (read, "Czyta plik z DOS-u i zwraca tekst (pliki binarne jako poczatek w hex).", {"path": S(DOSP), "limit": N("najwiecej bajtow, domyslnie 20000")}, ["path"], RO),
    "pc_write_file": (write, "Zapisuje plik tekstowy w DOS-ie (zastepuje istniejacy). Nazwy 8.3.", {"path": S(DOSP), "text": S("tresc")}, ["path", "text"], DEL),
    "pc_download": (download, "Kopiuje plik z DOS-u na tego Maca, bajt w bajt.", {"path": S(DOSP), "local_path": S("dokad na Macu"), "overwrite": F("zastap istniejacy plik na Macu")}, ["path", "local_path"], RW),
    "pc_upload": (upload, "Kopiuje plik z tego Maca do DOS-u, bajt w bajt (zastepuje istniejacy). Nazwy 8.3.", {"local_path": S("plik na Macu"), "path": S(DOSP)}, ["local_path", "path"], DEL),
    "pc_reboot": (reboot, "Restartuje komputer i czeka, az znow odpowie. Dziala tez, gdy program sie zawiesil, o ile przerwania sa wlaczone. Niezapisane dane i RAM-dysk przepadaja.",
        {"cold": F("pelny restart z testem pamieci"), "timeout": N("ile sekund czekac na powrot, domyslnie 120")}, [], DEL),
}
def handle(m):
    p = m.get("params") or {}; k = m["method"]
    if k == "initialize": return {"protocolVersion": p.get("protocolVersion", "2025-06-18"), "capabilities": {"tools": {}}, "serverInfo": {"name": "puppet", "version": "1.0"},
        "instructions": "Zdalna obsluga prawdziwego komputera z DOS-em (386-Pentium) w sieci lokalnej. Zacznij od pc_info. To fizyczny sprzet: formatowanie, FDISK i kasowanie plikow sa nieodwracalne, pytaj o nie uzytkownika. Nazwy plikow 8.3."}
    if k == "ping": return {}
    if k == "tools/list":
        host = {"host": S("adres IP komputera; potrzebny tylko, gdy jest ich kilka albo nie znajduje sie sam")}
        return {"tools": [{"name": n, "description": d, "inputSchema": {"type": "object", "properties": {**pr, **host}, "required": rq}, "annotations": an} for n, (_, d, pr, rq, an) in TOOLS.items()]}
    if k == "tools/call":
        n = p.get("name")
        if n not in TOOLS: raise KeyError(n)
        a = p.get("arguments") or {}
        try: return {"content": TOOLS[n][0](a), "isError": False}
        except (Error, OSError) as e:
            if isinstance(e, Offline): AG.pop(a.get("host") or os.environ.get("PUPPET_HOST") or "", None)
            return {"content": [T(str(e))], "isError": True}
        except (KeyError, ValueError, TypeError) as e: return {"content": [T(f"Zle parametry: {e!r}")], "isError": True}
    raise KeyError(k)
def main():
    for line in sys.stdin:
        if not line.strip(): continue
        try: m = json.loads(line)
        except ValueError: r = {"id": None, "error": {"code": -32700, "message": "zly JSON"}}
        else:
            if "id" not in m or "method" not in m: continue      # powiadomienia
            try: r = {"id": m["id"], "result": handle(m)}
            except KeyError as e: r = {"id": m["id"], "error": {"code": -32601, "message": f"nieznane: {e}"}}
            except Exception as e: r = {"id": m["id"], "error": {"code": -32603, "message": repr(e)}}
        sys.stdout.write(json.dumps({"jsonrpc": "2.0", **r}, ensure_ascii=False) + "\n"); sys.stdout.flush()
if __name__ == "__main__": main()
