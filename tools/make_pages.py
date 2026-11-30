#!/usr/bin/env python3
"""Generate the initial stock-sized art and the native text anchors."""
from math import cos, radians, sin
from pathlib import Path
from xml.etree import ElementTree

root = Path(__file__).resolve().parents[1] / "src"
blue, ochre, grey, red = "#7caacb", "#b28859", "#aeb3b1", "#de5b46"
cream, dark, dull = "#dddac4", "#0c1014", "#566774"


def line(x, y, x2, y2, color, width=1):
    return f'<path d="M{x},{y}L{x2},{y2}" fill="none" stroke="{color}" stroke-width="{width}"/>'


def anchor(name, x, y, h, color):
    return (f'<g id="{name}"><path d="M{x},{y}V{y-h}" fill="none" '
            f'stroke="{color}" stroke-width="1"/></g>')


def path(d, fill, stroke=None, width=1):
    edge = f' stroke="{stroke}" stroke-width="{width}"' if stroke and stroke != "none" else ""
    return f'<path d="{d}" fill="{fill}"{edge}/>'


def rect(x, y, w, h, color, radius=0, stroke=None):
    right, bottom, r = x+w, y+h, radius
    if not r:
        return path(f"M{x},{y}H{right}V{bottom}H{x}Z", color, stroke)
    inset = (r*5523+5000)//10000
    return path((f"M{x+r},{y}H{right-r}C{right-r+inset},{y} {right},{y+r-inset} {right},{y+r}"
                 f"V{bottom-r}C{right},{bottom-r+inset} {right-r+inset},{bottom} {right-r},{bottom}"
                 f"H{x+r}C{x+r-inset},{bottom} {x},{bottom-r+inset} {x},{bottom-r}"
                 f"V{y+r}C{x},{y+r-inset} {x+r-inset},{y} {x+r},{y}Z"),color,stroke)


def ellipse(cx, cy, rx, ry, fill, stroke, width=1):
    dx, dy = (rx*5523+5000)//10000, (ry*5523+5000)//10000
    x0,x1,y0,y1 = cx-rx,cx+rx,cy-ry,cy+ry
    return path((f"M{x1},{cy}C{x1},{cy+dy} {cx+dx},{y1} {cx},{y1}"
                 f"C{cx-dx},{y1} {x0},{cy+dy} {x0},{cy}"
                 f"C{x0},{cy-dy} {cx-dx},{y0} {cx},{y0}"
                 f"C{cx+dx},{y0} {x1},{cy-dy} {x1},{cy}Z"),fill,stroke,width)


def corners(shift, stock_values=False, speed_icons="", label_colors=(blue, ochre, grey, red), shift_art=None):
    xs, ys = (13, 13, 467, 467), (20, 166, 20, 166)
    art, tabs = [], []
    shift_art = shift_art or {}
    for i, (x, y, color) in enumerate(zip(xs, ys, label_colors)):
        label = anchor(f"l{i}", x, y, 10, color)
        if i == 0:
            label += speed_icons
        if i in shift:
            label = f'<g id="main{i}">{label}</g>'
        bottom = (68 if i % 2 == 0 else 212) if stock_values else y+33
        height, ink = (35, "#cdd0c2") if stock_values else (25, cream)
        value = anchor(f"v{i}", x, bottom, height, ink)
        if i in shift_art:
            value = f'<g id="value{i}">{value}</g>'
        art += [label, value]
        if i in shift:
            w = shift[i]
            x0 = x-3 if i<2 else x+3-w
            tabs += [f'<g id="tab{i}">', rect(x0, y-16, w, 22, color, 3),
                     anchor(f"s{i}", x0+w//2, y, 10, dark)]
            if i in shift_art:
                tabs.append(shift_art[i](x0 + w//2, y))
            tabs.append('</g>')
    return art + [f'<g id="shift">{"".join(tabs)}</g>']


def write(device, art, background=dark):
    canvas = ['<svg xmlns="http://www.w3.org/2000/svg" width="480" height="220" viewBox="0 0 480 220">',
              rect(0,0,480,220,background)]
    (root / device / "source" / f"{device}.svg").write_text("\n".join(canvas+art+["</svg>", ""]))


orbit = []
for rx, ry, ink in ((142,38,"#485c66"),(118,30,"#344d5b"),(89,19,"#2c3a45")):
    orbit.append(ellipse(240,108,rx,ry,"none",ink))
orbit += [line(97,108,383,108,"#23323c"), line(240,66,240,150,"#23323c"),
          ellipse(240,108,17,17,"#20313b","#6b7b7d"),
          ellipse(240,108,8,8,"#ba9262","#ddc7a6"),
          ellipse(236,104,3,3,"#e7d7ba","none"),
          line(195,153,285,153,"#273741"), line(214,157,266,157,"#273741")]
for i, color in enumerate((blue,ochre,red)):
    art = ellipse(240,108,8,8,dark,color) + ellipse(240,108,4,4,color,"none")
    halo = f'<g id="halo{i}">{ellipse(240,108,12,12,"none",color)}</g>'
    orbit.append(f'<g id="sat{i}" transform="translate({62*(i-1)} 0)">{art}{halo}</g>')
motion = {
    "orbitSine": "M0,15C3,15 4,10 8,10C12,10 13,20 17,20C21,20 22,15 25,15",
    "orbitTriangle": "M0,15L6,10L19,20L25,15",
    "orbitSlip": "M0,17C4,19 7,19 9,18C13,17 15,12 16,10C19,15 21,17 25,18",
}
icons = "".join(f'<g id="{name}" display="none">{path(d, "none", blue, 1.4)}</g>'
                for name, d in motion.items())
write("orbit", orbit+corners({0:78,2:58,3:69}, stock_values=True, speed_icons=icons), background="#000000")

pulsar = [anchor("title",240,32,17,cream),
          '<g id="sampleMode">' + anchor("mode",240,60,12,grey) + '</g>',
          anchor("source",240,187,12,blue),
          rect(80,72,320,94,"#111b24",8,"#395765"), rect(89,82,302,74,"#0b141c",3)]
for x in (92,166,240,314,388):
    pulsar.append(line(x,85,x,154,"#263844"))
pulsar += [line(92,119,388,119,"#42616f"),
           '<path d="M85,67h17m276,0h17m-310,104h17m276,0h17" fill="none" stroke="#887054" stroke-width="1"/>']
panel = [rect(55,48,370,124,"#121d26",10,"#719bb6"),rect(73,82,334,45,"#243947",4),
         anchor("bTitle",240,74,12,blue),anchor("bName",240,113,18,cream),
         anchor("bSource",240,140,9,grey),anchor("bHelp",240,157,9,cream)]
pulsar += corners({0:65,3:103})
pulsar.append('<g id="browser">'+''.join(panel)+'</g>')
write("pulsar", pulsar)

wave_picture = (root / "wave" / "source" / "wave.svg.make").read_bytes().split(b"\n", 3)[3]
wave_art = ElementTree.fromstring(wave_picture)
wave_labels = tuple(wave_art.find(f".//*[@id='ppgText{i}']")[0].attrib["stroke"] for i in range(4))


def filter_env_gauge(cx, title_baseline):
    cy = title_baseline + 45
    ink = "#cdd0c2"

    def point(degrees, radius):
        angle = radians(degrees)
        return round(cx + sin(angle) * radius), round(cy - cos(angle) * radius)

    track = [point(a, 36) for a in range(-75, 76, 5)]
    dial = [path("M" + "L".join(f"{x},{y}" for x, y in track), "none", "#506064")]
    for angle in range(-75, 76, 15):
        extent = 29 if angle in (-75, 0, 75) else 32
        dial.append(line(*point(angle, extent), *point(angle, 36), ink))
    dial += [line(cx - 46, cy - 4, cx - 39, cy - 4, ink),
             line(cx + 39, cy - 4, cx + 46, cy - 4, ink),
             line(cx + 42, cy - 7, cx + 42, cy - 1, ink),
             f'<g transform="translate({cx} {cy})"><g id="envNeedle">'
             + line(0, 0, 0, -28, ink, 1.8) + "</g></g>",
             ellipse(cx, cy, 2, 2, ink, "none")]
    return "".join(dial)


virus = [anchor("mode",240,195,12,blue),
           ellipse(240,111,135,61,"#111e22","#374e54"),
           ellipse(240,113,126,54,"#0d1a1b","#54726b"),
           ellipse(240,113,111,45,"none","#29443d"),
           '<path d="M116,92Q157,57 217,55M262,168Q326,163 363,134M137,147Q178,166 218,167" fill="none" stroke="#49665e" stroke-width="1.3"/>',
           line(167,111,313,111,"#223834"),line(240,64,240,154,"#223834")]
for x,y,r in ((183,95,2),(201,139,1),(279,79,2),(312,125,2),(260,144,1),(146,113,2),(291,129,1),(181,118,1)):
    virus.append(ellipse(x,y,r,r,"#39564d","none"))
virus += corners({0:100,1:55,2:112,3:116}, stock_values=True, label_colors=wave_labels,
                 shift_art={3:filter_env_gauge})
write("virus", virus, background="#000000")

optic = root / "optic" / "source" / "optic.svg"
controls_start = '  <g id="opticControls">\n'
title_start = '<g id="discName">'
prefix, remainder = optic.read_text().split(controls_start, 1)
_, suffix = remainder.split(title_start, 1)
controls = "\n".join(corners({0:69,1:61,2:85,3:117}, stock_values=True, label_colors=wave_labels))
optic.write_text(prefix + controls_start + controls + "\n  </g>\n" + title_start + suffix)
