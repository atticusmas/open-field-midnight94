#!/usr/bin/env python3
"""Extend the published v0.14 landscape quick reference with the v0.15 devices."""

import argparse
import hashlib
import io
from html import escape
from pathlib import Path
import re

import fitz
from reportlab.lib.colors import HexColor
from reportlab.lib.enums import TA_RIGHT
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen import canvas
from reportlab.platypus import Paragraph


ROOT = Path(__file__).resolve().parents[1]
PREVIOUS = ROOT / "docs/OP-1-Field-Quick-Reference-v0.14.pdf"
PREVIOUS_SHA256 = "e012380866c4bab801ce696e4acf3558cd85e14cf745d2bb613ea20dd3b53430"
LEFT = 36.75
RIGHT = 436.5
PANEL = 368.25
SCREEN_TOP = 375
SCREEN_BOTTOM = 544.5
PAPER = HexColor("#fcfcfb")
INK = HexColor("#202426")
MUTED = HexColor("#53595f")
RULE = HexColor("#d5d8d8")
COLORS = tuple(HexColor(value) for value in ("#132746", "#b38e5e", "#8c959a", "#f05022"))
ENCODERS = ("Blue", "Ochre", "Gray", "Red")
HOLD_SHIFT = "Hold Shift and turn"
SHIFT_LEGEND = "Hold Shift and turn for fine adjustment or the listed function"
FACE, BOLD, MONO = "LiberationSans", "LiberationSans-Bold", "LiberationMono"

SPREADS = (
    ("Synths", "Bark", "Fret"),
    ("Synths", "Optic", "Organ"),
    ("Synths", "Plonk", "SID"),
    ("Synths", "Virus", "Wave"),
    ("Effects", "Ampig", "Cube"),
    ("Effects", "Orbit", "Pong"),
    ("Effects", "Skatter", "Split"),
    ("Effects", "Squash", "Syrup"),
)
# Page, column and the editable panel text's SHA-256. Copy the original PDF
# region only while its wording matches. Edited panels use the same typesetter.
CARRYOVER = {
    "Fret": (0, 1, "0accd845d7583d82fcb78f183eb84e1849d646383565f8b4d9420459df4101fe"),
    "Organ": (1, 0, "1d6b53796041e1d9fa410dccc9f13941236694407f8586e52f54331f8e40913d"),
    "Plonk": (1, 1, "d32ec0f2f1eed2a37501685336391bc1317f5781ff7eefbd799ed2116e17944f"),
    "SID": (2, 0, "d98b71b826ca6762b31178663b20705b31d2e6314233b9e61eb412ee606b9297"),
    "Pong": (4, 0, "b9a85c008337d6a1375b5c6b4fb3972a3c952a5e01eec067f0587ffdf3aefb5d"),
    "Skatter": (4, 1, "8ce8469bbf5852313872aaeff9459b4a7c6345d5d73c5cadee00fcbf2897b87a"),
    "Split": (5, 0, "08575ef294da65f2830847bec7140cc83963f42e4bc0d52b3c7055fb4f212c5a"),
    "Squash": (5, 1, "7b0f8684047871903d8a1dd7e84064a9db340a93bc8598f81e9373871325642e"),
    "Syrup": (6, 0, "c75d4915673574c202331b8f14677f0c57b64b8eb211523ac7e603f4d3d2c8ea"),
}
OLD_TRY_NOTES = {"Skatter", "Syrup"}
INLINE = re.compile(r"`([^`]+)`|\*\*([^*]+)\*\*|\[([^\]]+)\]\((https://[^)]+)\)|<br>")


def digest(data):
    return hashlib.sha256(data).hexdigest()


def markup(text):
    chunks = []
    off = 0
    for match in INLINE.finditer(text):
        chunks.append(escape(text[off:match.start()]))
        code, bold, name, url = match.groups()
        if code:
            chunks.append(f'<font name="{MONO}">{escape(code)}</font>')
        elif bold:
            chunks.append(f"<b>{escape(bold)}</b>")
        elif name:
            chunks.append(f'<link href="{escape(url)}" color="#315d81"><b>{escape(name)}</b></link>')
        else:
            chunks.append("<br/>")
        off = match.end()
    chunks.append(escape(text[off:]))
    return "".join(chunks)


def manual_copy(path):
    return {
        name: content.strip()
        for name, content in re.findall(
            r"^### ([^\n]+)\n(.*?)(?=^#{1,3} |\Z)",
            path.read_text(encoding="utf-8"), re.M | re.S,
        )
    }


def panel_copy(text):
    intro, table, *notes = text.split("\n\n")
    headings, divider, *lines = table.splitlines()
    if headings != "| Turn | Click |" or divider != "| --- | --- |" or len(lines) != 4:
        raise ValueError(f"Expected four Turn and Click rows for {intro[:40]}")
    rows = []
    for line in lines:
        turn, click = (part.strip() for part in line.strip("|").split("|"))
        rows.append((turn, click))
    shifted = []
    if notes[:1] == [f"**{HOLD_SHIFT}**"]:
        heading, divider, line = notes[1].splitlines()
        if heading != "| " + " | ".join(ENCODERS) + " |" or divider != "| --- | --- | --- | --- |":
            raise ValueError(f"Expected the four encoder colors for {intro[:40]}")
        shifted = [part.strip() for part in line.strip("|").split("|")]
        if len(shifted) != len(ENCODERS):
            raise ValueError(f"Expected four shift cells for {intro[:40]}")
        notes = notes[2:]
    return intro, rows, shifted, notes


def isolate(legacy, index, crop, omit_try=False):
    """Remove text outside the copied region so it cannot leak into search."""
    piece = fitz.open()
    piece.insert_pdf(legacy, from_page=index, to_page=index, links=False, annots=False)
    source = piece[0]
    w, h = source.rect.width, source.rect.height
    for rect in (
        (0, 0, w, crop.y0), (0, crop.y1, w, h),
        (0, crop.y0, crop.x0, crop.y1), (crop.x1, crop.y0, w, crop.y1),
    ):
        if not fitz.Rect(rect).is_empty:
            source.add_redact_annot(rect, fill=False, cross_out=False)
    if omit_try:
        source.add_redact_annot((crop.x0, 342, crop.x1, 356), fill=PAPER.rgb(), cross_out=False)
    source.apply_redactions(images=0, graphics=0, text=0)
    return piece


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--previews", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--copy", type=Path, default=ROOT / "docs/FIELD-MANUAL.md")
    parser.add_argument("--font-dir", type=Path, default=Path("/usr/share/fonts/truetype/liberation"))
    args = parser.parse_args()
    if digest(PREVIOUS.read_bytes()) != PREVIOUS_SHA256:
        parser.error("The v0.14 manual does not match the published reference")
    copy = manual_copy(args.copy)
    for family, file in (
        (FACE, "LiberationSans-Regular.ttf"), (BOLD, "LiberationSans-Bold.ttf"),
        (MONO, "LiberationMono-Regular.ttf"),
    ):
        pdfmetrics.registerFont(TTFont(family, str(args.font_dir / file)))
    pdfmetrics.registerFontFamily(FACE, normal=FACE, bold=BOLD)
    regular = ParagraphStyle("regular", fontName=FACE, fontSize=10.75, leading=13.5, textColor=INK)
    introduction = ParagraphStyle("intro", parent=regular, fontSize=11.75, leading=13.6, textColor=MUTED)
    note = ParagraphStyle("note", parent=regular, fontSize=10.25, leading=12.1, textColor=MUTED)
    control = ParagraphStyle("control", parent=regular, fontSize=10.75, leading=13.1)
    shift_detail = ParagraphStyle("shift detail", parent=regular, fontSize=9.75, leading=11.2)
    file_note = ParagraphStyle("file note", parent=shift_detail, textColor=MUTED, alignment=TA_RIGHT)
    link_name = "Unofficial quick reference"
    footer = "Pack release v0.15 · Open-Field 0.31 / base v49 / N2 · OP-1 Field OS 1.7.3+0"

    legacy = fitz.open(PREVIOUS)
    width, height = legacy[0].rect.width, legacy[0].rect.height
    buffer = io.BytesIO()
    art = canvas.Canvas(buffer, pagesize=(width, height), invariant=1)

    def text(value, x, baseline, size, font=FACE, color=INK, right=False):
        art.setFont(font, size)
        art.setFillColor(color)
        if right:
            art.drawRightString(x, height - baseline, value)
        else:
            art.drawString(x, height - baseline, value)

    def rule(x, y, w, h):
        art.setFillColor(RULE)
        art.rect(x, height - y - h, w, h, stroke=0, fill=1)

    def paragraph(value, x, top, w, style, limit):
        p = Paragraph(markup(value), style)
        _, depth = p.wrap(w, height)
        if top + depth > limit:
            raise ValueError(f"Copy reaches {top + depth:.1f} pt with {limit} pt available: {value[:75]!r}")
        p.drawOn(art, x, height - top - depth)
        return top + depth

    def page(number, section):
        art.setFillColor(PAPER)
        art.rect(0, 0, width, height, stroke=0, fill=1)
        if section == "Reference":
            text("midnight94 packs", LEFT, 33, 10, BOLD)
            text(link_name, 133.1, 33, 10, color=MUTED)
            text(section, RIGHT + PANEL, 33, 10, BOLD, right=True)
            rule(LEFT, 42.75, 768, 0.75)
        if number == 1:
            text(SHIFT_LEGEND, RIGHT + PANEL, 60, 10, color=MUTED, right=True)
        start = 71 if number == 1 else 54.5
        rule(420.49, start, 0.53, SCREEN_BOTTOM - start)
        rule(LEFT, 558, 768, 0.75)
        text(footer, LEFT, 572.25, 9, MONO, MUTED)
        text(f"{number:02d} / {len(SPREADS) + 1:02d}", RIGHT + PANEL, 572.25,
             9, MONO, right=True)

    def symbol(x, center, color, turn):
        art.setFillColor(color)
        if not turn:
            art.circle(x + 4.7, height - center, 4.25, stroke=0, fill=1)
            return
        art.roundRect(x + 1.9, height - center - 3, 5.8, 7.1, 0.65, stroke=0, fill=1)
        art.rect(x + 3.1, height - center + 4.8, 3.5, 0.9, stroke=0, fill=1)
        art.rect(x + 0.2, height - center - 4.3, 9.25, 0.8, stroke=0, fill=1)

    def frame(x, name):
        image = args.previews / f"{name.lower()}-main.png"
        h = PANEL * 220 / 480
        y = height - SCREEN_TOP - h
        art.saveState()
        border = art.beginPath()
        border.roundRect(x, y, PANEL, h, 3.8)
        art.clipPath(border, stroke=0, fill=0)
        art.drawImage(str(image), x, y, width=PANEL, height=h, mask="auto")
        art.restoreState()

    def card(name, body, x, number):
        intro, rows, shifted, notes = panel_copy(body)
        offset = 16.5 if number == 1 else 0
        text(name, x, 79.5 + offset, 27)
        paragraph(intro, x, 88.5 + offset, PANEL - 7, introduction, 136.5 + offset)
        clicks = any(right for _, right in rows)
        text("Turn", x + 15.5, 145.5 + offset, 10, BOLD, MUTED)
        if clicks:
            text("Click", x + 205.75, 145.5 + offset, 10, BOLD, MUTED)
        rule(x, 152.25 + offset, PANEL, 0.75)
        top = 159 + offset
        for color, cells in zip(COLORS, rows):
            ends = []
            for column, cell in enumerate(cells):
                if not cell:
                    continue
                move = x + 190.25 * column
                label, *description = cell.split("<br>", 1)
                symbol(move, top + 7.5, color, column == 0)
                text(label.strip("*"), move + 15.5, top + 11, 11.75, BOLD)
                end = top + 13.5
                if description:
                    w = 162.5 if column else 165 if clicks else PANEL - 24
                    end = paragraph(description[0], move + 15.5, end, w, control, 362)
                ends.append(end)
            top = max(ends) + 5
        if shifted:
            top += 4
            text(HOLD_SHIFT, x, top + 9, 10, BOLD, MUTED)
            if notes:
                paragraph(notes[0], x + 108, top, PANEL - 108, file_note, top + 13)
                notes = notes[1:]
            rule(x, top + 13.5, PANEL, 0.75)
            bottom = top
            width = PANEL / len(ENCODERS)
            for i, (color, encoder, cell) in enumerate(zip(COLORS, ENCODERS, shifted)):
                if not cell:
                    continue
                left = x + i * width
                label, description = cell.split("<br>", 1)
                symbol(left, top + 23, color, True)
                text(encoder, left + 15.5, top + 26.5, 9.75, color=MUTED)
                text(label.strip("*"), left, top + 39, 11, BOLD)
                bottom = max(bottom, paragraph(description, left, top + 42, width - 7, shift_detail, 371))
            top = bottom + 3
        if notes:
            top = max(top + 4.5, 339 if len(notes) == 1 else 300)
            for part in notes:
                top = paragraph(part, x, top, PANEL - 3, note, 370) + 4.5
        frame(x, name)

    retained = {}
    for index, (section, *names) in enumerate(SPREADS, 1):
        page(index, section)
        for col, (name, x) in enumerate(zip(names, (LEFT, RIGHT))):
            start = CARRYOVER.get(name)
            if start and digest(copy[name].encode()) == start[2]:
                retained[(index - 1, col)] = (*start[:2], name in OLD_TRY_NOTES)
            else:
                card(name, copy[name], x, index)
        art.showPage()

    page(len(SPREADS) + 1, "Reference")
    for x, column in (
        (LEFT, ("Controls", "Install", "Notice")),
        (RIGHT, ("Your files",)),
    ):
        top = 63
        for index, name in enumerate(column):
            text(name, x, top + 15, 17 if index else 23, BOLD if index else FACE)
            top += 26
            for part in copy[name].split("\n\n"):
                top = paragraph(part, x, top, PANEL - 7, introduction, 490) + 8
            top += 13
            if index + 1 < len(column):
                rule(x, top - 5, PANEL, 0.75)
                top += 4
    art.save()

    output = fitz.open(stream=buffer.getvalue(), filetype="pdf")
    for i, (section, *names) in enumerate(SPREADS):
        p = output[i]
        header_source = 0 if section == "Synths" else 3
        header = fitz.Rect(0, 0, width, 44)
        with isolate(legacy, header_source, header) as strip:
            p.show_pdf_page(header, strip, 0, clip=header)
        if i == 0:
            legend = fitz.Rect(LEFT - 2, 49, 229, 65)
            with isolate(legacy, 0, legend) as strip:
                p.show_pdf_page(legend, strip, 0, clip=legend)
        for col, x in enumerate((LEFT, RIGHT)):
            if (i, col) not in retained:
                continue
            source_page, source_col, omit_try = retained[(i, col)]
            old_x = (LEFT, RIGHT)[source_col]
            top = 69 if source_page == 0 else 53
            crop = fitz.Rect(old_x - 2, top, old_x + PANEL + 2, 547)
            target = crop + (x - old_x, 0, x - old_x, 0)
            with isolate(legacy, source_page, crop, omit_try) as piece:
                p.show_pdf_page(target, piece, 0, clip=crop)

    output.set_metadata({
        "title": "Midnight94 Packs v0.15 — Quick Reference",
        "author": "Midnight94 / Field Engine Lab",
        "subject": "OP-1 Field 1.7.3+0 with Open-Field 0.31, base 49 and N2",
    })
    outline = []
    for index, (section, *names) in enumerate(SPREADS, 1):
        if index == 1 or SPREADS[index - 2][0] != section:
            outline.append([1, section, index])
        outline.extend([2, name, index] for name in names)
    outline.append([1, "Reference", len(SPREADS) + 1])
    output.set_toc(outline, collapse=0)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    try:
        output.save(args.out, garbage=4, deflate=True, no_new_id=True)
    finally:
        output.close()
        legacy.close()


if __name__ == "__main__":
    main()
