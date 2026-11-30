#!/usr/bin/env python3
"""Regenerate Virus's three high-Q rows at the stock 44.1 kHz cutoff points."""
from math import pi, tan
from pathlib import Path

root = Path(__file__).resolve().parents[1]
rows = []
for damping in (0.25, 0.07, 0.0008):
    points = []
    for index in range(33):
        frequency = 62 * (13200 / 62) ** (index / 32)
        g = tan(pi * frequency / 44100)
        a = 1 / (1 + g * (g + damping))
        b = g * a
        c = g * b
        points.append(f"{{{round(a*32768)},{round(b*32768)},{round(c*32768)}}}")
    rows.append("    {" + ", ".join(points) + "},")
(root / "src/virus/source/high_resonance.inc").write_text("\n".join(rows) + "\n")
