#!/usr/bin/env python3
"""Prueft src/lang.c: jeder T("...") uebersetzt, Platzhalter gleich, nichts doppelt,
kein bekannter Text ohne T()."""
import glob, os, re, sys
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../src"))
LIT = r'"((?:[^"\\]|\\.)*)"'
pairs = re.findall(r'\{\s*' + LIT + r',\s*' + LIT + r'\s*\}', open("lang.c", encoding="utf-8").read())
tab = dict(pairs); bad = []; used = set()
spec = lambda s: re.findall(r'%[-.0-9]*l?[a-z%]', s)
if len(tab) != len(pairs): bad.append("doppelte Eintraege")
bad += ["Platzhalter: " + d for d, e in pairs if spec(d) != spec(e)]
for f in sorted(glob.glob("*.c")):
    if f == "lang.c": continue
    s = open(f, encoding="utf-8").read()
    s = re.sub(r'/\*.*?\*/', '', s, flags=re.S)
    s = "\n".join(l for l in s.split("\n") if not l.startswith("#include"))
    for m in re.finditer(LIT, s):
        t = m.group(1); wrapped = s[:m.start()].endswith("T(")
        if t in tab: used.add(t)
        if wrapped and t not in tab: bad.append("%s: ohne Uebersetzung: %s" % (f, t))
        if not wrapped and (t in tab or re.search("[äöüßÄÖÜ]", t)) and "|" not in t \
           and not re.search(r'static const[^;]*$', s[:m.start()]):
            bad.append("%s: ohne T(): %s" % (f, t))
bad += ["unbenutzt: " + t for t in tab if t not in used]
print("\n".join(bad) if bad else "Sprachen: %d Texte, alles uebersetzt" % len(tab)); sys.exit(bool(bad))
