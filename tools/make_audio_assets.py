#!/usr/bin/env python3
"""Author the WaveEdit starter bank and the shared sine lookup table."""
from pathlib import Path
import math
import struct
import wave

root = Path(__file__).resolve().parents[1]
sidecars = root / "assets" / "sidecars"


def wav(path, rate, words):
    with wave.open(str(path), "wb") as file:
        file.setparams((1, 2, rate, len(words), "NONE", "not compressed"))
        file.writeframes(struct.pack(f"<{len(words)}h", *words))


def encode(samples):
    return [round(max(-1, min(1, x)) * 32760) for x in samples]


def write_list(path, words, per_line=16):
    text = ",\n".join("    " + ", ".join(map(str, words[i:i+per_line]))
                      for i in range(0, len(words), per_line))
    path.write_text(text + "\n")


bank_dir = sidecars / "wave-banks"
bank_dir.mkdir(parents=True, exist_ok=True)
for name, kind in [("Bronze Thread", 0), ("Soft Prism", 1), ("Night Lattice", 2)]:
    values = []
    for frame in range(64):
        position = frame / 63
        for i in range(256):
            p = 2 * math.pi * i / 256
            if kind == 0:
                x = .46 * math.sin(p) + .20 * position * math.sin(3*p)
                x += .22 * math.sin(6*p + position*math.pi) + .07 * position * math.sin(11*p)
            elif kind == 1:
                x = .59 * math.sin(p) + .26 * math.sin(2*p + position*math.pi)
                x += .12 * position * math.sin(4*p)
            else:
                x = sum(.33 * ((-.83 + 1.65*position)**(h-1)) * math.sin(p*h)/h**.64
                        for h in range(1, 13))
                x += .19 * math.sin(2*p + 4*math.pi*position)
            values.append(x)
    wav(bank_dir / f"{name}.wav", 44100, encode(values))

common = root / "src/common"
write_list(common / "sine_quarter.inc",
           [round(32767*math.sin(math.pi*i/512)) for i in range(257)])
