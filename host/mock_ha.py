"""Test-Home-Assistant. Schaltet nichts Echtes.

    python3 host/mock_ha.py [Port] [Adresse] [Stopp-Datei]

Andere Geraete: MOCK_DATA=<datei>

Zugang aus der App: host = <Adresse des Rechners>:<Port>, token = test
"""
import json, os, re, sys, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 18123
ADDR = sys.argv[2] if len(sys.argv) > 2 else "127.0.0.1"
STOP = sys.argv[3] if len(sys.argv) > 3 else None
E = {}
for l in open(os.environ.get("MOCK_DATA") or os.path.join(os.path.dirname(os.path.abspath(__file__)), "mock_data.txt"), encoding="utf-8"):
    if l.strip() and l[0] != "#":
        f = [x.strip() for x in l.split("|")] + [""] * 3
        E[f[0]] = dict(name=f[1], area=f[2], dc=f[3], unit=f[4], state=f[5], a=f[6], b=f[7], ch=0)

def setst(e, v, **kw):
    if e in E: E[e].update(state=v, ch=int(time.time()), **kw)
def source(e, v):
    """Wie am AV-Receiver: ein Eingang zur Zeit, Beamer aus schaltet alle ab."""
    setst(e, v)
    inputs = ("switch.playstation", "switch.youtube")
    if e in inputs and v == "on":
        setst("switch.beamer", "on")
        [setst(i, "off") for i in inputs if i != e]
    if e == "switch.beamer" and v == "off": [setst(i, "off") for i in inputs]
def later(sec, *a, **kw): 
    t = threading.Timer(sec, setst, a, kw); t.daemon = True; t.start()

def call(dom, srv, e, d):
    if e not in E: return
    if dom == "cover":
        if srv == "stop_cover": return setst(e, "open", a="50")
        up = srv == "open_cover"; setst(e, "opening" if up else "closing")
        return later(4, e, "open" if up else "closed", a="100" if up else "0")
    if srv == "set_temperature": E[e]["b"] = str(d["temperature"]); return
    if srv == "select_option":
        setst(e, d["option"])
        if e == "input_select.tablet":      # wie die Automation: Szene merken, Taste zuruecksetzen
            later(.3, "input_select.aktive_szene", {"T1": "Relax", "T2": "TV", "T3": "Essen"}.get(d["option"], "Keine"))
            later(3, e, "Bereit")
        return
    if dom == "lock": return setst(e, "unlocked" if srv == "unlock" else "locked")
    on = "on" if srv == "turn_on" else "off"
    if e.startswith("scene."): return setst(e, "2026")
    if e in ("switch.beamer", "switch.playstation", "switch.youtube"):
            t = threading.Timer(4, source, (e, on)); t.daemon = True; t.start(); return
    setst(e, on)

class H(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def do_POST(self):
        d = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        if self.headers["Authorization"] != "Bearer test": return self.out(401, "nein")
        if self.path == "/api/template":
            if "area_name" in d["template"]:
                return self.out(200, "@" + "".join("\n%s|%s|%s|%s" % (i, e["name"], e["area"], e["dc"]) for i, e in E.items()))
            ids = re.findall(r"'([a-z0-9_]+\.[a-z0-9_]+)'", d["template"])
            r = ["@|%d" % (time.time() - time.altzone if time.localtime().tm_isdst else time.time() - time.timezone)]
            for i in ids:
                e = E.get(i) or dict(name="", unit="", dc="", a="", b="", ch=0, state="unknown")
                cl = i.startswith("climate.")
                r.append("|".join([i, str(e["ch"]), e["name"], e["unit"], e["dc"], e["a"], e["b"], "0.5" if cl else "", e["state"]]))
            return self.out(200, "\n".join(r))
        _, _, _, dom, srv = self.path.split("/")
        print(dom + "/" + srv, d["entity_id"], d.get("temperature", d.get("option", "")), flush=True)
        for e in d["entity_id"]: call(dom, srv, e, d)
        self.out(200, "[]")
    def out(self, c, t):
        b = t.encode(); self.send_response(c); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
def watch():
    while not os.path.exists(STOP): time.sleep(.1)
    os._exit(0)
if STOP: threading.Thread(target=watch, daemon=True).start()
ThreadingHTTPServer((ADDR, PORT), H).serve_forever()
