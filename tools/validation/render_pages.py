#!/usr/bin/env python3
"""Render exact packed artwork with UI callback events captured on the host."""
import argparse
from pathlib import Path
import re
import subprocess
import xml.etree.ElementTree as ET

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("--host",type=Path,required=True)
parser.add_argument("--out",type=Path,required=True)
args=parser.parse_args()
args.out.mkdir(parents=True,exist_ok=True)
NS="http://www.w3.org/2000/svg"
ET.register_namespace("",NS)

def tag(name):
    return f"{{{NS}}}{name}"

def rgb(word):
    n=int(word)
    return f"#{((n>>11)&31)*255//31:02x}{((n>>5)&63)*255//63:02x}{(n&31)*255//31:02x}"

def anchor_coordinates(node):
    shape=next(iter(node),None)
    if shape is None:return None
    if shape.tag.split("}")[-1]=="path":
        d=shape.get("d","")
        m=re.fullmatch(r"[mM]\s*([-\d.]+)[,\s]+([-\d.]+)\s*([vV])\s*([-\d.]+)\s*",d)
        if m:
            x,y,cmd,last=m.groups()
            y,last=float(y),float(last)
            target=y+last if cmd=="v" else last
            return x,str(max(y,target)),max(7,abs(target-y)),shape.get("stroke","#dddac4")
    return None

def frame_svgs(f):
    ops=f.read_text().splitlines()
    name=next((line.split("\t")[1] for line in ops if line.startswith("PICTURE\t")),"")
    packed=f.parent/(name+".packed")
    if not packed.is_file():return
    raw=packed.read_bytes()
    original=raw[raw.index(b"<svg"):raw.rfind(b"</svg>")+6]
    states={}
    flags, transforms, texts, overlay={},{},{},[]
    stage=""
    for line in ops:
        tokens=line.split("\t")
        op,data=tokens[0],tokens[1:]
        if op=="FRAME":
            if stage:states[stage]=(flags.copy(),transforms.copy(),texts.copy(),overlay[:])
            stage=data[0]
        elif op=="TICK":overlay=[]
        elif op=="SHOW":flags[data[0]]=data[1]!="0"
        elif op=="MOVE":transforms[data[0]]=list(map(int,data[1:]))
        elif op=="TEXT":texts[data[0]]=data[1:]
        elif op in ("LINE","BOX","PAINT"):overlay.append(tokens)
    if stage:states[stage]=(flags,transforms,texts,overlay)
    for state,(flags,transforms,texts,overlay) in states.items():
        svg=ET.fromstring(original)
        svg.set("width","480")
        svg.set("height","220")
        nodes={node.get("id"):node for node in svg.iter() if node.get("id")}
        for ident,visible in flags.items():
            if ident in nodes:
                node=nodes[ident]
                node.set("display","inline" if visible else "none")
                if "style" in node.attrib:
                    node.set("style",re.sub(r"display\s*:\s*[^;]+;?","",node.attrib["style"]))
        for ident,matrix in transforms.items():
            if ident in nodes:
                nodes[ident].set("transform","matrix("+" ".join(f"{x/1024:g}" for x in matrix)+")")
        for ident,(text,width,align) in texts.items():
            if ident not in nodes:continue
            node=nodes[ident]
            coords=anchor_coordinates(node)
            if not coords:continue
            x,y,size,color=coords
            for child in list(node):node.remove(child)
            add=ET.SubElement(node,tag("text"),{"x":x,"y":y,
                "font-size":f"{size*1.03:g}","fill":color,
                "font-family":"DejaVu Sans","font-weight":"500",
                "text-anchor":{"0":"start","1":"middle","2":"end"}.get(align,"start")})
            if int(width)>0 and (len(text)*size*.59)>int(width):
                add.set("textLength",width)
                add.set("lengthAdjust","spacingAndGlyphs")
            add.text=text
        for token in overlay:
            op=token[0]
            if op=="LINE":
                x,y,x2,y2,width,col=token[1:]
                ET.SubElement(svg,tag("line"),{"x1":x,"y1":y,"x2":x2,"y2":y2,"stroke-width":width,"stroke":rgb(col)})
            elif op=="BOX":
                x,y,w,h,col=token[1:]
                ET.SubElement(svg,tag("rect"),{"x":x,"y":y,"width":w,"height":h,"fill":rgb(col)})
            else:
                x,y,body,col,scale=token[1:]
                new=ET.SubElement(svg,tag("text"),{"x":x,"y":str(int(y)+int(scale)*7),"fill":rgb(col),
                    "font-family":"DejaVu Sans Mono","font-size":str(int(scale)*7)})
                new.text=body
        yield state,svg

for f in sorted(args.host.glob("*/ui.tsv")):
    for state,svg in frame_svgs(f):
        name=args.out/f"{f.parent.name}-{state}"
        path=name.with_suffix(".svg")
        ET.ElementTree(svg).write(path,encoding="utf-8",xml_declaration=True)
        subprocess.run(["inkscape",str(path),"--export-type=png",
                        "--export-width=960","--export-background=#0c1014",
                        "--export-background-opacity=1",
                        "--export-filename="+str(name.with_suffix(".png"))],
                       stdout=subprocess.DEVNULL,stderr=subprocess.PIPE,check=True)
