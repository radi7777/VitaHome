#!/usr/bin/env python3
"""Erzeugt src/icons.h (MDI-Symbole als Alphamasken) und die LiveArea-Bilder.

Braucht Pillow und rsvg-convert (brew install librsvg).
Aufruf: python3 tools/make_assets.py <cache-ordner>
Symbole: Material Design Icons, Apache 2.0.
"""
import io, os, re, subprocess, sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE = sys.argv[1]
URL = "https://raw.githubusercontent.com/Templarian/MaterialDesign-SVG/master/svg/%s.svg"
SIZES = (22, 28, 36)
ICONS = """home sofa silverware-fork-knife countertop bed shower toilet desk door stairs stairs-down
flower home-roof garage car teddy-bear server lightning-bolt
thermometer water-percent molecule-co2 leaf window-open-variant window-closed-variant radiator
ceiling-light lightbulb floor-lamp led-strip-variant pine-tree power
weather-sunset television white-balance-sunny movie-open palette
projector controller-classic apple speaker
blinds-horizontal power-socket-de fan air-conditioner lock lock-open-variant motion-sensor
dishwasher washing-machine desktop-classic camera sprinkler-variant shield-check
solar-power transmission-tower battery-high battery-charging fire cash meter-gas gauge
script-text gesture-tap-button eye help-circle-outline
wifi wifi-off cog chevron-up chevron-down chevron-left chevron-right stop plus minus check""".split()

def svg(name):
    p = os.path.join(CACHE, name + ".svg")
    if not os.path.exists(p):
        subprocess.run(["curl", "-sfL", "-o", p, URL % name], check=True)
    return p

def mask(name, size):
    png = subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size), svg(name)],
                         check=True, capture_output=True).stdout
    return Image.open(io.BytesIO(png)).convert("RGBA").getchannel("A")

def icons_h():
    cname = lambda n: "IC_" + n.upper().replace("-", "_")
    out = ["/* Erzeugt von tools/make_assets.py - nicht von Hand aendern.",
           " * Material Design Icons (pictogrammers.com), Apache 2.0. */",
           "#ifndef ICONS_H", "#define ICONS_H", "", "enum {"]
    out += ["    %s," % cname(n) for n in ICONS]
    out += ["    IC_COUNT", "};", "/* ab hier nur Bedienelemente, nicht waehlbar */",
            "#define IC_CHOICES IC_WIFI", "extern const char *const icon_names[IC_COUNT];", "",
            "#ifdef ICONS_DATA",
            "const char *const icon_names[IC_COUNT] = {"] + ['    "%s",' % n for n in ICONS] + ["};"]
    out += ["static const int icon_size[3] = { %d, %d, %d };" % SIZES]
    for s in SIZES:
        out.append("static const unsigned char icon_px%d[IC_COUNT][%d] = {" % (s, s * s))
        for n in ICONS:
            out.append("    {" + ",".join(str(b) for b in mask(n, s).tobytes()) + "},")
        out.append("};")
    out += ["#endif", "", "#endif", ""]
    open(os.path.join(ROOT, "src/icons.h"), "w").write("\n".join(out))

def font(size, w="Bold"):
    return ImageFont.truetype(os.path.join(ROOT, "fonts/Inter-%s.ttf" % w), size)

def tint(m, col):
    im = Image.new("RGBA", m.size, col + (0,)); im.putalpha(m); return im

def save8(im, path):
    """Die Vita nimmt fuer die LiveArea nur 8-Bit-Palettenbilder."""
    im.convert("RGB").quantize(colors=256).save(os.path.join(ROOT, "sce_sys", path))

def house(size, icon):
    im = Image.new("RGBA", (size * 4, size * 4), (14, 17, 23, 255))
    d = ImageDraw.Draw(im); k = size * 4 / 128
    glow = Image.new("RGBA", im.size, (0, 0, 0, 0))
    ImageDraw.Draw(glow).ellipse([24 * k, 24 * k, 104 * k, 104 * k], fill=(245, 180, 40, 110))
    im.alpha_composite(glow.filter(ImageFilter.GaussianBlur(14 * k)))
    m = mask(icon, int(80 * k)); im.alpha_composite(tint(m, (250, 190, 50)), (int(24 * k), int(22 * k)))
    return im.resize((size, size), Image.LANCZOS)

def livearea():
    save8(house(128, "home-lightbulb"), "icon0.png")
    bg = Image.new("RGBA", (840, 500), (14, 17, 23, 255)); d = ImageDraw.Draw(bg)
    g = Image.new("RGBA", bg.size, (0, 0, 0, 0))
    ImageDraw.Draw(g).ellipse([520, -160, 960, 260], fill=(245, 170, 40, 70))
    bg.alpha_composite(g.filter(ImageFilter.GaussianBlur(90)))
    d.text((40, 40), "VitaHome", font=font(44), fill=(255, 255, 255))
    d.text((42, 96), "Dashboards für Home Assistant", font=font(20, "Regular"), fill=(150, 160, 176))
    save8(bg, "livearea/contents/bg.png")
    st = Image.new("RGBA", (280, 158), (26, 32, 43, 255))
    m = mask("home-lightbulb", 92); st.alpha_composite(tint(m, (250, 190, 50)), (94, 14))
    ImageDraw.Draw(st).text((140, 130), "Dashboard", font=font(20), fill=(255, 255, 255), anchor="mm")
    save8(st, "livearea/contents/startup.png")
    open(os.path.join(ROOT, "sce_sys/livearea/contents/template.xml"), "w").write(
        '<?xml version="1.0" encoding="utf-8"?>\n<livearea style="a1" format-ver="01.00" content-rev="1">\n'
        '  <livearea-background><image>bg.png</image></livearea-background>\n'
        '  <gate><startup-image>startup.png</startup-image></gate>\n</livearea>\n')

os.makedirs(CACHE, exist_ok=True)
icons_h(); livearea()
