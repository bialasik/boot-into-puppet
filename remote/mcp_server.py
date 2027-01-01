#!/usr/bin/env python3
"""MCP server (stdio): gives Claude tools to operate a computer running the PUPPET floppy. Standard library only."""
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
def view(g):
    """The screen as reply content: text or an image."""
    t = g.text()
    if t:
        rows, v = t; x, y = v["cur"]
        return [T("\n".join(rows).rstrip() + f"\n--- mode {v['mode']:02X}h, {v['cols']}x{v['rows']}, cursor: row {y + 1}, column {x + 1}")]
    png, d = g.screenshot(); return [T(f"Graphics screen {d}"), {"type": "image", "data": base64.b64encode(png).decode(), "mimeType": "image/png"}]

def info(a):
    g = agent(a); i = g.connect(); mem = g.intr(0x12).ax; x = g.intr(0x21, ax=0x3000).ax; n, sh = g.program(); eq = g.peek(0, 0x475, 1)[0]
    dy = []
    for d in range(2, 26):
        r = g.intr(0x21, ax=0x3600, dx=d + 1)
        if r.ax != 0xffff: dy.append(f"{chr(65 + d)}: {r.ax * r.bx * r.cx // 1024} KB free of {r.ax * r.dx * r.cx // 1024} KB")
    st = "waiting for a command" if g.at_prompt() else f"running {n}"
    return [T(f"Address {g.host}, MAC {i.mac}, card IRQ {i.irq if i.irq != 255 else 'unknown'}\nDOS {x & 255}.{x >> 8:02}, base memory {mem} KB, hard disks according to the BIOS: {eq}\nDrives: {'; '.join(dy) or 'floppies only'}\n"
              f"Working directory (RAM disk, lost on restart): {i.tmp}\\\nState: {st}")]
def screen(a): return view(agent(a))
def keys(a):
    g = agent(a); g.keys(a["text"], bool(a.get("raw"))); time.sleep(min(float(a.get("wait", 0.5)), 30)); return view(g)
def run(a):
    g = agent(a); r = g.run(a["command"], min(float(a.get("timeout", 30)), 600))
    if not r["done"]: return [T("The command is still running or waiting for a key. Use pc_wait, pc_screen or pc_keys."), *view(g)]
    o = r["output"].rstrip()
    return [T(f"Exit code: {r['errorlevel']}\n" + (o or "(nothing on standard output, the screen is below)"))] + ([] if o else view(g))
def wait(a):
    g = agent(a); end = time.time() + min(float(a.get("timeout", 30)), 600); txt = a.get("text")
    while time.time() < end:
        if txt and txt.lower() in g.screen().lower(): return [T("Found."), *view(g)]
        if not txt and g.at_prompt(): return [T("The computer is waiting for a command."), *view(g)]
        time.sleep(0.4)
    return [T("Timed out waiting."), *view(g)]
def ls(a):
    p = a["path"].replace("/", "\\"); p += "*.*" if p[-1:] in "\\:" else "" if "*" in p or "?" in p else "\\*.*"
    e = agent(a).listdir(p); return [T("\n".join(f"{x['name']:13}{'<DIR>' if x['dir'] else x['size']:>10}  {x['time']}" for x in e) or "(empty or no such directory)")]
def read(a):
    b = agent(a).read(a["path"], min(int(a.get("limit", 20000)), 200000))
    if b"\0" in b[:4000]: return [T(f"Binary file, first {min(len(b), 512)} bytes:\n" + "\n".join(f"{i:06x}  {b[i:i + 16].hex(' '):47}  " + "".join(chr(c) if 32 <= c < 127 else "." for c in b[i:i + 16]) for i in range(0, min(len(b), 512), 16)))]
    return [T(b.decode(puppet.CP).replace("\r\n", "\n").rstrip("\x1a"))]
def write(a):
    b = a["text"].replace("\r\n", "\n").replace("\n", "\r\n").encode(puppet.CP, "replace"); agent(a).write(a["path"], b); return [T(f"Wrote {len(b)} bytes to {a['path']}")]
def download(a):
    p = os.path.abspath(os.path.expanduser(a["local_path"]))
    if os.path.exists(p) and not a.get("overwrite"): raise Error(f"{p} already exists. Change the name or pass overwrite=true.")
    b = agent(a).read(a["path"]); open(p, "wb").write(b); return [T(f"Downloaded {len(b)} bytes to {p}")]
def upload(a):
    b = open(os.path.expanduser(a["local_path"]), "rb").read(); agent(a).write(a["path"], b); return [T(f"Uploaded {len(b)} bytes to {a['path']}")]
def reboot(a):
    g = agent(a); ok = g.reboot(bool(a.get("cold")), min(float(a.get("timeout", 120)), 300))
    return [T("The computer is back up and answering." if ok else "Restart sent, but the computer does not answer yet. It may be booting from another disk, or the floppy is not in the drive.")]

S = lambda d: {"type": "string", "description": d}
N = lambda d: {"type": "number", "description": d}
F = lambda d: {"type": "boolean", "description": d}
RO, RW, DEL = {"readOnlyHint": True}, {"readOnlyHint": False, "destructiveHint": False}, {"readOnlyHint": False, "destructiveHint": True}
DOSP = "DOS path, e.g. C:\\AUTOEXEC.BAT"
TOOLS = {  # name: (function, description, parameters, required, annotations)
    "pc_info": (info, "Information about the old DOS computer: address, memory, drives and whether it is waiting for a command. A good start.", {}, [], RO),
    "pc_screen": (screen, "Current screen: text in text mode, a PNG image in graphics mode (CGA, EGA, VGA).", {}, [], RO),
    "pc_run": (run, "Runs a DOS command and returns its output and exit code. Several lines work like a batch file. For programs that print something and end; start full-screen programs with pc_keys.",
        {"command": S("command, e.g. DIR C:\\, or several lines"), "timeout": N("how many seconds to wait, default 30")}, ["command"], DEL),
    "pc_keys": (keys, "Types text and keys, then returns the screen. Special keys in angle brackets: <ENTER> <ESC> <TAB> <BS> <UP> <DOWN> <LEFT> <RIGHT> <HOME> <END> <PGUP> <PGDN> <INS> <DEL> <F1>..<F12> <CTRL-C> <ALT-X> <SHIFT-TAB>, and <LT> is the less-than sign.",
        {"text": S("e.g. edit c:\\config.sys<ENTER>"), "raw": F("send codes through the keyboard controller; needed by games and programs that bypass the BIOS"), "wait": N("how many seconds to wait before reading the screen, default 0.5")}, ["text"], DEL),
    "pc_wait": (wait, "Waits until the given text appears on the screen, or without text, until the computer is back at the command prompt.", {"text": S("text to look for, case does not matter"), "timeout": N("seconds, default 30")}, [], RO),
    "pc_list": (ls, "Lists files in a DOS directory.", {"path": S("directory or pattern, e.g. C:\\ or C:\\GAMES\\*.EXE")}, ["path"], RO),
    "pc_read_file": (read, "Reads a file from DOS and returns its text (for binary files, the beginning in hex).", {"path": S(DOSP), "limit": N("maximum number of bytes, default 20000")}, ["path"], RO),
    "pc_write_file": (write, "Writes a text file in DOS (replaces an existing one). 8.3 names.", {"path": S(DOSP), "text": S("contents")}, ["path", "text"], DEL),
    "pc_download": (download, "Copies a file from DOS to this computer, byte for byte.", {"path": S(DOSP), "local_path": S("where to put it on this computer"), "overwrite": F("replace an existing file on this computer")}, ["path", "local_path"], RW),
    "pc_upload": (upload, "Copies a file from this computer to DOS, byte for byte (replaces an existing one). 8.3 names.", {"local_path": S("file on this computer"), "path": S(DOSP)}, ["local_path", "path"], DEL),
    "pc_reboot": (reboot, "Restarts the computer and waits until it answers again. Also works when a program hangs, as long as interrupts are on. Unsaved data and the RAM disk are lost.",
        {"cold": F("full restart with the memory test"), "timeout": N("how many seconds to wait for it to come back, default 120")}, [], DEL),
}
def handle(m):
    p = m.get("params") or {}; k = m["method"]
    if k == "initialize": return {"protocolVersion": p.get("protocolVersion", "2025-06-18"), "capabilities": {"tools": {}}, "serverInfo": {"name": "puppet", "version": "1.0"},
        "instructions": "Remote operation of a real DOS computer (386 to Pentium) on the local network. Start with pc_info. This is physical hardware: formatting, FDISK and deleting files cannot be undone, so ask the user first. File names are 8.3."}
    if k == "ping": return {}
    if k == "tools/list":
        host = {"host": S("the computer's IP address; only needed when there are several or it is not found automatically")}
        return {"tools": [{"name": n, "description": d, "inputSchema": {"type": "object", "properties": {**pr, **host}, "required": rq}, "annotations": an} for n, (_, d, pr, rq, an) in TOOLS.items()]}
    if k == "tools/call":
        n = p.get("name")
        if n not in TOOLS: raise KeyError(n)
        a = p.get("arguments") or {}
        try: return {"content": TOOLS[n][0](a), "isError": False}
        except (Error, OSError) as e:
            if isinstance(e, Offline): AG.pop(a.get("host") or os.environ.get("PUPPET_HOST") or "", None)
            return {"content": [T(str(e))], "isError": True}
        except (KeyError, ValueError, TypeError) as e: return {"content": [T(f"Bad parameters: {e!r}")], "isError": True}
    raise KeyError(k)
def main():
    for line in sys.stdin:
        if not line.strip(): continue
        try: m = json.loads(line)
        except ValueError: r = {"id": None, "error": {"code": -32700, "message": "bad JSON"}}
        else:
            if "id" not in m or "method" not in m: continue      # notifications
            try: r = {"id": m["id"], "result": handle(m)}
            except KeyError as e: r = {"id": m["id"], "error": {"code": -32601, "message": f"unknown: {e}"}}
            except Exception as e: r = {"id": m["id"], "error": {"code": -32603, "message": repr(e)}}
        sys.stdout.write(json.dumps({"jsonrpc": "2.0", **r}, ensure_ascii=False) + "\n"); sys.stdout.flush()
if __name__ == "__main__": main()
