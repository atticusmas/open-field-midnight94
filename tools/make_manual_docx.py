#!/usr/bin/env python3
"""Create an editable landscape Word copy of the Midnight94 quick reference."""

import argparse
import io
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from docx import Document
from docx.enum.section import WD_ORIENT
from docx.enum.table import WD_ROW_HEIGHT_RULE
from docx.enum.text import WD_TAB_ALIGNMENT
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Pt, RGBColor
import fitz

from make_manual import (
    CARRYOVER, COLORS, ENCODERS, HOLD_SHIFT, INLINE, LEFT, PANEL, PREVIOUS,
    RIGHT, ROOT, SCREEN_BOTTOM, SCREEN_TOP, SHIFT_LEGEND, SPREADS,
    digest, manual_copy, panel_copy,
)


def element(tag, **attributes):
    node = OxmlElement(f"w:{tag}")
    for key, value in attributes.items():
        node.set(qn(f"w:{key}"), str(value))
    return node


def tune(paragraph, leading, after=0, before=0):
    fmt = paragraph.paragraph_format
    fmt.line_spacing = Pt(leading)
    fmt.space_before = Pt(before)
    fmt.space_after = Pt(after)


def words(paragraph, text, size=10.75, bold=False, color="202426", mono=False):
    run = paragraph.add_run(text)
    run.font.name = "Liberation Mono" if mono else "Liberation Sans"
    run.font.size = Pt(size)
    run.font.bold = bold
    run.font.color.rgb = RGBColor.from_string(color)
    return run


def prose(paragraph, text, size=11.75, leading=13.6, after=7, color="53595F"):
    tune(paragraph, leading, after)
    offset = 0
    for match in INLINE.finditer(text):
        words(paragraph, text[offset:match.start()], size, color=color)
        code, bold, label, url = match.groups()
        if code:
            words(paragraph, code, size, mono=True, color=color)
        elif bold:
            words(paragraph, bold, size, bold=True, color=color)
        elif label:
            hyperlink = OxmlElement("w:hyperlink")
            referenced = paragraph.part.relate_to(url,
                "http://schemas.openxmlformats.org/officeDocument/2006/relationships/hyperlink",
                is_external=True)
            hyperlink.set(qn("r:id"), referenced)
            target = words(paragraph, label, size, bold=True, color="315D81")
            hyperlink.append(target._element)
            paragraph._p.append(hyperlink)
        else:
            paragraph.add_run().add_break()
        offset = match.end()
    words(paragraph, text[offset:], size, color=color)


def configure(table, widths):
    table.autofit = False
    for column, w in zip(table.columns, widths):
        column.width = Pt(w)
    properties = table._tbl.tblPr
    margins = element("tblCellMar")
    borders = element("tblBorders")
    for side in ("top", "left", "bottom", "right"):
        margins.append(element(side, w=0, type="dxa"))
        borders.append(element(side, val="nil"))
    properties.append(margins)
    properties.append(borders)
    for row in table.rows:
        row._tr.get_or_add_trPr().append(element("cantSplit"))
        for cell, w in zip(row.cells, widths):
            cell.width = Pt(w)
            tune(cell.paragraphs[0], 1)


def rule(paragraph):
    borders = element("pBdr")
    borders.append(element("bottom", val="single", sz=5, space=4, color="D5D8D8"))
    paragraph._p.get_or_add_pPr().append(borders)


def encoder_table(cell, rows):
    controls = cell.add_table(rows=5, cols=2)
    configure(controls, (190.25, PANEL - 190.25))
    for column, label in enumerate(("Turn", "Click")):
        if column and not any(click for _, click in rows):
            continue
        p = controls.cell(0, column).paragraphs[0]
        tune(p, 13, after=10)
        words(p, label, 10, True, "53595F")
        rule(p)
    for index, (pair, rgb) in enumerate(zip(rows, COLORS), 1):
        color = rgb.hexval()[2:].upper()
        for column, text in enumerate(pair):
            if not text:
                continue
            target = controls.cell(index, column)
            label, *other = text.split("<br>", 1)
            p = target.paragraphs[0]
            tune(p, 13, after=2)
            words(p, "▪ " if column == 0 else "● ", 10.75, color=color)
            words(p, label.strip("*"), 11.75, True)
            if other:
                p = target.add_paragraph()
                p.paragraph_format.left_indent = Pt(11)
                p.paragraph_format.right_indent = Pt(9)
                prose(p, other[0], 10.75, 12.6, 5, "202426")


def shift_table(cell, shifted, file_note):
    p = cell.add_paragraph()
    words(p, HOLD_SHIFT, 10, True, "53595F")
    if file_note:
        p.paragraph_format.tab_stops.add_tab_stop(Pt(PANEL), WD_TAB_ALIGNMENT.RIGHT)
        words(p, "\t", 10)
        prose(p, file_note, 9.75, 12, color="53595F")
    tune(p, 12, after=8, before=5)
    rule(p)
    width = PANEL / len(ENCODERS)
    table = cell.add_table(rows=1, cols=len(ENCODERS))
    configure(table, (width,) * len(ENCODERS))
    for target, encoder, item, color in zip(table.rows[0].cells, ENCODERS, shifted, COLORS):
        if not item:
            continue
        p = target.paragraphs[0]
        tune(p, 12)
        words(p, "▪ ", 10.75, color=color.hexval()[2:].upper())
        words(p, encoder, 9.75, color="53595F")
        label, description = item.split("<br>", 1)
        p = target.add_paragraph()
        tune(p, 13, after=2)
        words(p, label.strip("*"), 11, True)
        p = target.add_paragraph()
        p.paragraph_format.right_indent = Pt(7)
        prose(p, description, 9.75, 11.2, 0, "202426")
    tune(cell.paragraphs[-1], 1)


def picture(legacy, name, raw, previews):
    old = CARRYOVER.get(name)
    if old and digest(raw.encode()) == old[2]:
        p, column, _ = old
        x = (LEFT, RIGHT)[column]
        rect = fitz.Rect(x, SCREEN_TOP, x + PANEL, SCREEN_BOTTOM)
        return io.BytesIO(legacy[p].get_pixmap(matrix=fitz.Matrix(2, 2), clip=rect).tobytes("png"))
    return str(previews / f"{name.lower()}-main.png")


def add_picture(p, source, width, text):
    tune(p, width * 220 / 480 + 1)
    graphic = p.add_run().add_picture(source, width=Pt(width), height=Pt(width * 220 / 480))
    graphic._inline.docPr.set("descr", text)


def top_line(doc, width, section, index):
    h = doc.add_paragraph()
    tune(h, 13, after=16 if index else 10)
    if index:
        h.paragraph_format.page_break_before = True
    h.paragraph_format.tab_stops.add_tab_stop(Pt(96.35))
    h.paragraph_format.tab_stops.add_tab_stop(Pt(width), WD_TAB_ALIGNMENT.RIGHT)
    words(h, "midnight94 packs", 10, True)
    words(h, "\tUnofficial quick reference", 10, color="53595F")
    words(h, "\t" + section, 10, True)
    rule(h)
    if not index:
        p = doc.add_paragraph()
        tune(p, 14, after=5)
        p.paragraph_format.tab_stops.add_tab_stop(Pt(width), WD_TAB_ALIGNMENT.RIGHT)
        for number, (label, color) in enumerate(zip(ENCODERS, COLORS)):
            if number:
                words(p, "     ", 10)
            words(p, "● ", 10, color=color.hexval()[2:].upper())
            words(p, label, 10, color="53595F")
        words(p, "\t" + SHIFT_LEGEND, 10, color="53595F")


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--previews", type=Path, required=True)
    cli.add_argument("--out", type=Path, required=True)
    cli.add_argument("--copy", type=Path, default=ROOT / "docs/FIELD-MANUAL.md")
    args = cli.parse_args()
    copy = manual_copy(args.copy)
    with fitz.open(PREVIOUS) as legacy:
        doc = Document()
        section = doc.sections[0]
        page = legacy[0].rect
        section.orientation = WD_ORIENT.LANDSCAPE
        section.page_width, section.page_height = Pt(page.width), Pt(page.height)
        section.left_margin, section.right_margin = Pt(LEFT), Pt(page.width - RIGHT - PANEL)
        section.top_margin, section.bottom_margin, section.footer_distance = Pt(23), Pt(29), Pt(19)
        doc._element.insert(0, element("background", color="FCFCFB"))
        doc.core_properties.title = "Midnight94 Packs v0.15 — Quick Reference"
        doc.core_properties.author = "Midnight94 / Field Engine Lab"
        normal = doc.styles["Normal"]
        normal.font.name, normal.font.size = "Liberation Sans", Pt(10.75)
        p = section.footer.paragraphs[0]
        tune(p, 12, after=0)
        p.paragraph_format.tab_stops.add_tab_stop(Pt(768), WD_TAB_ALIGNMENT.RIGHT)
        words(p, "Pack release v0.15 · Open-Field 0.31 / base v49 / N2 · OP-1 Field OS 1.7.3+0", 9, color="53595F", mono=True)
        words(p, "\t", 9)
        p._p.append(element("fldSimple", instr="PAGE"))
        words(p, " / ", 9, mono=True)
        p._p.append(element("fldSimple", instr="NUMPAGES"))
        for i, (group, *names) in enumerate(SPREADS):
            top_line(doc, 768, group, i)
            spread = doc.add_table(rows=2, cols=3)
            configure(spread, (PANEL, RIGHT - LEFT - PANEL, PANEL))
            spread.rows[0].height = Pt(322 if i else 312)
            spread.rows[0].height_rule = WD_ROW_HEIGHT_RULE.AT_LEAST
            for col, name in zip((0, 2), names):
                intro, rows, shifted, notes = panel_copy(copy[name])
                cell = spread.cell(0, col)
                p = cell.paragraphs[0]
                tune(p, 31, 6)
                words(p, name, 27)
                prose(cell.add_paragraph(), intro, after=8)
                encoder_table(cell, rows)
                tune(cell.paragraphs[-1], 1)
                if shifted:
                    shift_table(cell, shifted, notes[0] if notes else "")
                    notes = notes[1:]
                for note in notes:
                    prose(cell.add_paragraph(), note, 10.25, 12.1, 4)
                add_picture(spread.cell(1, col).paragraphs[0],
                            picture(legacy, name, copy[name], args.previews),
                            PANEL, f"{name} device screen")
        top_line(doc, 768, "Reference", len(SPREADS))
        reference = doc.add_table(rows=1, cols=3)
        configure(reference, (PANEL, RIGHT - LEFT - PANEL, PANEL))
        for col, names in ((0, ("Controls", "Install", "Notice")), (2, ("Your files",))):
            cell = reference.cell(0, col)
            for i, name in enumerate(names):
                p = cell.paragraphs[0] if i == 0 else cell.add_paragraph()
                tune(p, 27 if i == 0 else 23, after=6, before=10 if i else 0)
                words(p, name, 23 if i == 0 else 17, bold=i > 0)
                for part in copy[name].split("\n\n"):
                    prose(cell.add_paragraph(), part, after=8)
        buffer = io.BytesIO()
        doc.save(buffer)
        args.out.parent.mkdir(parents=True, exist_ok=True)
        with ZipFile(buffer) as inner, ZipFile(args.out, "w", compression=ZIP_DEFLATED) as outer:
            for name in sorted(inner.namelist()):
                outer.writestr(ZipInfo(name), inner.read(name), compress_type=ZIP_DEFLATED)


if __name__ == "__main__":
    main()
